#include "links.hh"
#include "node.hh"
#include <algorithm>
#include <filesystem>

namespace js {
// Module records own the execution state. Their declarative bindings are
// Scheme globals shared with importing code and the namespace's getters.
// The graph is populated before any body runs. Only registered roots and
// job arguments carry movable Scheme values across allocations.
struct ModuleGraph {
    struct Module {
        size_t id=0;
        struct Dependency {
            size_t id;
            bool deferred;
        };
        std::vector<Dependency> deps;
        struct Request {
            size_t id=0;
            bool builtin=false;
            ErrorKind kind=ErrorKind::Type;
            std::string error;
        };
        std::unordered_map<String,Request,TextHash,std::equal_to<>> requests;
        V *ns=nullptr, *deferred=nullptr, *body=nullptr, *error=nullptr, *completion=nullptr, *descriptor=nullptr;
        bool async=false;
        enum Status { Fresh, Visiting, Waiting, Done, Failed } status=Fresh;
        size_t index=0,ancestor=0,order=0,pending=0;
        Module *root=nullptr;
        std::vector<Module *> parents;
    };
    std::unordered_map<size_t,Module> modules;
    size_t sequence=0;
    Module *entry=nullptr;

    static V *hold(VM &vm,V value) {
        V *cell=scheme_root(vm.ctx);
        vm.ctx->write(V(cell),*cell,value);
        return cell;
    }
    void add(VM &vm,Slots args) {
        V descriptor=args[0];
        bool named=is(descriptor,SC_KIND_VECTOR);
        size_t id=integer(named?field(descriptor,0):descriptor);
        auto &m=modules[id];
        if(m.ns) throw std::logic_error("duplicate module record");
        m.id=id;
        if(named) m.descriptor=hold(vm,descriptor);
        m.ns=hold(vm,args[1]);
        m.body=hold(vm,args[2]);
        m.async=args[3]==yes;
        for(size_t i=0;i<size(args[4]);++i) {
            int64_t entry=integer(field(args[4],i));
            m.deps.push_back({size_t(entry<0?~entry:entry),entry<0});
        }
        for(size_t i=0;i<size(args[5]);i+=2) {
            String name(text(field(args[5],i)));
            V target=field(args[5],i+1);
            auto &request=m.requests[std::move(name)];
            if(target==yes) request.builtin=true;
            else if(isFix(target)) request.id=integer(target);
            else {
                if(text(field(target,0))==U"SyntaxError") request.kind=ErrorKind::Syntax;
                request.error=utf8(text(field(target,1)));
            }
        }
    }
    static void complete(VM &vm,Module &m) {
        m.status=Module::Done;
        m.order=0;
        if(m.completion) vm.fulfill(*m.completion,undef);
    }
    static void fail(VM &vm,Module &m,V reason) {
        if(m.status==Module::Failed||m.status==Module::Done) return;
        m.error=hold(vm,reason);
        m.status=Module::Failed;
        m.order=0;
        if(!m.root) m.root=&m;
        if(m.completion) vm.reject(*m.completion,*m.error);
        for(auto *parent:m.parents) fail(vm,*parent,*m.error);
    }
    static void ready(Module &m,std::vector<Module *> &list) {
        for(auto *parent:m.parents) {
            if(parent->status!=Module::Waiting||parent->root->status==Module::Failed) continue;
            if(--parent->pending) continue;
            list.push_back(parent);
            if(!parent->async) ready(*parent,list);
        }
    }
    static void resume(VM &vm,V &id,V &value,bool rejected) {
        auto &m=vm.moduleGraph->modules.at(integer(id));
        if(m.status==Module::Failed) return;
        if(rejected) { fail(vm,m,value); return; }
        complete(vm,m);
        std::vector<Module *> list;
        ready(m,list);
        std::sort(list.begin(),list.end(),[](Module *a,Module *b){return a->order<b->order;});
        for(auto *parent:list) {
            if(parent->status==Module::Failed) continue;
            if(run(vm,*parent)&&!parent->async) complete(vm,*parent);
        }
    }
    static bool run(VM &vm,Module &m) {
        V result=vm.protectedCall(*m.body,undef,{});
        if(field(result,0)==no) { fail(vm,m,field(result,1)); return false; }
        if(m.async) {
            V promise=field(result,1);
            if(!hasType(promise,Type::Promise))
                throw std::logic_error("async module did not return a promise");
            vm.observePromise(promise,fix(m.id),resume);
        }
        return true;
    }
    // A deferred request contributes its transitive async roots at the
    // position of that request. Other modules stay linked but unevaluated.
    using Seen=std::unordered_set<Module *>;
    static bool evaluated(const Module &m) {
        // An individual synchronous member may have finished while a
        // top-level await in its strongly connected component is pending.
        auto state=m.root?m.root->status:m.status;
        return state==Module::Done||state==Module::Failed;
    }
    void gather(Module &m,Seen &seen,Seen &added,std::vector<Module *> &list) {
        if(!seen.insert(&m).second||m.status==Module::Visiting||evaluated(m)) return;
        if(m.async) {
            if(added.insert(&m).second) list.push_back(&m);
            return;
        }
        for(auto dep:m.deps) gather(modules.at(dep.id),seen,added,list);
    }
    std::vector<Module *> evaluationList(Module &m) {
        Seen seen,added;
        std::vector<Module *> list;
        for(auto dep:m.deps) {
            auto &target=modules.at(dep.id);
            if(dep.deferred) gather(target,seen,added,list);
            else if(added.insert(&target).second) list.push_back(&target);
        }
        return list;
    }
    bool readyForSync(Module &m,Seen &seen) {
        if(!seen.insert(&m).second||evaluated(m)) return true;
        if(m.status!=Module::Fresh||m.async) return false;
        for(auto dep:m.deps) if(!readyForSync(modules.at(dep.id),seen)) return false;
        return true;
    }
    V deferred(VM &vm,Module &m) {
        if(m.deferred) return *m.deferred;
        Roots r(vm.ctx);
        size_t count=vm.shape(*m.ns).props.size();
        V &ns=r.keep(vm.object(Type::ModuleNamespace,0,count));
        field(ns,Proto)=nil;
        for(size_t i=0;i<count;++i) {
            auto p=vm.shape(*m.ns).props[i];
            // A deferred namespace cannot be assimilated as a thenable.
            if(vm.symbols.contains(p.key)||vm.names[p.key]==U"then") continue;
            V value=vm.slot(*m.ns,i);
            if(p.flags&Accessor) vm.accessor(ns,p.key,field(value,0),undef,Permanent);
            else vm.define(ns,p.key,value,Permanent|ReadOnly);
        }
        V tag=vm.string(U"Deferred Module");
        vm.define(ns,vm.tagKey,tag,ReadOnly|Permanent|Hidden);
        // Give unevaluated namespaces their own shape. An inline cache
        // populated by an eager namespace must never skip evaluation.
        vm.restrictObject(ns,NonExtensible|Deferred);
        field(ns,Payload)=fix(m.id);
        m.deferred=hold(vm,ns);
        return ns;
    }
    // InnerModuleEvaluation. A dependency on a module still on the
    // stack is an edge within a cycle. Later requests for a member
    // wait on its cycle root, including any cached evaluation error.
    bool visit(VM &vm,Module &m,std::vector<Module *> &stack) {
        if(m.status!=Module::Fresh) return m.status!=Module::Failed;
        m.status=Module::Visiting;
        m.index=m.ancestor=++sequence;
        stack.push_back(&m);
        for(auto *dep:evaluationList(m)) {
            if(!visit(vm,*dep,stack)) {
                fail(vm,m,*dep->error);
                return false;
            }
            if(dep->status==Module::Visiting) m.ancestor=std::min(m.ancestor,dep->ancestor);
            else dep=dep->root;
            if(dep->status==Module::Failed) {
                fail(vm,m,*dep->error);
                return false;
            }
            if(dep->order) {
                ++m.pending;
                dep->parents.push_back(&m);
            }
        }
        if(m.async||m.pending) m.order=++sequence;
        if(!m.pending&&!run(vm,m)) return false;
        if(m.ancestor==m.index) {
            Module *p;
            do {
                p=stack.back();
                stack.pop_back();
                p->root=&m;
                p->status=p->order?Module::Waiting:Module::Done;
            } while(p!=&m);
        }
        return true;
    }
    Module &evaluate(VM &vm,Module &m) {
        std::vector<Module *> stack;
        if(!visit(vm,m,stack))
            for(auto *p:stack) fail(vm,*p,*m.error);
        return *m.root;
    }
    static void deliver(VM &vm,V &env,V &value,bool rejected) {
        if(field(env,5)==fix(0)) return;
        if(rejected) {
            field(env,5)=fix(0);
            vm.reject(field(env,0),value);
            return;
        }
        field(env,5)=fix(integer(field(env,5))-1);
        if(field(env,5)!=fix(0)) return;
        auto &graph=*vm.moduleGraph;
        auto &m=graph.modules.at(integer(field(env,1)));
        V ns=field(env,4)==yes?graph.deferred(vm,m):*m.ns;
        vm.fulfill(field(env,0),ns);
    }
    static V importJob(VM &vm,V &env,Slots,bool) {
        auto &graph=*vm.moduleGraph;
        auto &m=graph.modules.at(integer(field(env,1)));
        std::vector<Module *> list;
        if(field(env,4)==yes) {
            Seen seen,added;
            graph.gather(m,seen,added,list);
            if(list.empty()) {
                V ns=graph.deferred(vm,m);
                vm.fulfill(field(env,0),ns);
                return undef;
            }
        } else list.push_back(&m);
        field(env,5)=fix(list.size());
        for(auto *target:list) {
            auto &root=graph.evaluate(vm,*target);
            if(!root.completion) {
                root.completion=hold(vm,vm.object(Type::Promise));
                if(root.status==Module::Failed) vm.reject(*root.completion,*root.error);
                else if(root.status==Module::Done) vm.fulfill(*root.completion,undef);
            }
            vm.observePromise(*root.completion,env,deliver);
        }
        return undef;
    }
    // Resolve dynamic host requests in their job. Neither a missing
    // builtin nor initialization of an unused module can affect startup.
    static V importBuiltin(VM &vm,V &env,Slots,bool) {
        Roots roots(vm.ctx);
        V &reason=roots.keep(undef), &value=roots.keep(undef);
        if(vm.attempt(reason,[&]{ value=vm.nodeModule(text(field(env,1)),true); }))
            vm.fulfill(field(env,0),value);
        else vm.reject(field(env,0),reason);
        return undef;
    }
    static String options(VM &vm,V arg) {
        if(arg==undef) return {};
        if(!jsObject(arg)) throw GuestError(ErrorKind::Type,"invalid import options");
        Roots r(vm.ctx);
        V &attributes=r.keep(vm.get(arg,U"with"));
        if(attributes==undef) return {};
        if(!jsObject(attributes)) throw GuestError(ErrorKind::Type,"invalid import attributes");
        V &keys=r.keep(vm.keys(attributes,true));
        bool supported=true;
        String type;
        for(size_t i=0;i<length(keys);++i) {
            Key k=vm.keyOf(vm.indexGet(keys,i));
            unsigned flags;
            if(!vm.own(attributes,k,&flags)||(flags&Hidden)) continue;
            V value=vm.read(attributes,k);
            if(!isStr(value)) throw GuestError(ErrorKind::Type,"invalid attribute value");
            if(vm.names[k]!=U"type"||(text(value)!=U"json"&&text(value)!=U"text"&&text(value)!=U"bytes")) supported=false;
            else type=text(value);
        }
        if(!supported) throw GuestError(ErrorKind::Type,"unsupported import attribute");
        return type;
    }
    static V source(VM &vm,Text name,Text origin={}) {
        auto found=vm.moduleSources.find(name);
        if(found!=vm.moduleSources.end()) return *found->second;
        // Source Text Module Records do not expose a source object.
        // Resolve computed specifiers relative to the importing unit.
        if(!origin.empty()&&(name.starts_with(U"./")||name.starts_with(U"../")||
                             name.starts_with(U"/")||name.starts_with(U"file://"))) {
            auto path=std::filesystem::path(utf8(origin)).parent_path()/
                      utf8(name.starts_with(U"file://")?name.substr(7):name);
            std::error_code ec;
            if(std::filesystem::is_regular_file(path,ec))
                throw GuestError(ErrorKind::Syntax,"module does not support source-phase imports");
        }
        throw GuestError(ErrorKind::Type,"no source module: "+utf8(name));
    }
    static V importSource(VM &vm,Slots args) {
        if(args.size()==1) return source(vm,text(args[0]));
        Roots r(vm.ctx);
        V &promise=r.keep(vm.object(Type::Promise));
        V &reason=r.keep(undef), &value=r.keep(undef);
        if(vm.attempt(reason,[&]{
            V &name=r.keep(vm.stringOf(args[1]));
            if(!options(vm,args[2]).empty())
                throw GuestError(ErrorKind::Type,"invalid source module attributes");
            value=source(vm,text(name),text(args[0]));
        })) vm.fulfill(promise,value);
        else vm.reject(promise,reason);
        return promise;
    }
    // A computed name can identify a module outside the static graph.
    // Give the embedded Coil linker the live graph's public interfaces.
    // It only emits definitions for new modules, then returns the target
    // ID. No module body runs before the whole extension has been linked.
    size_t extend(VM &vm,Module &origin,V specifier,V attribute) {
        auto &owner=*vm.agent.primary;
        if(!links().extend||!owner.sourceCompiler||!origin.descriptor)
            throw GuestError(ErrorKind::Type,"no compiler for dynamic module: "+utf8(text(specifier)));
        Roots r(vm.ctx);
        V &name=r.keep(specifier), &type=r.keep(attribute);
        size_t count=0;
        for(auto &[id,m]:modules) if(m.descriptor) ++count;
        V &records=r.keep(vm.ctx->vector(count));
        size_t i=0;
        for(auto &[id,m]:modules)
            if(m.descriptor) vm.ctx->write(records,field(records,i++),*m.descriptor);
        int64_t status=0;
        auto args=r.slots(2);
        args[0]=links().extend(vm.ctx,field(*origin.descriptor,1),name,type,records,&status);
        if(status)
            throw GuestError(status==1?ErrorKind::Type:ErrorKind::Syntax,utf8(text(args[0])));
        V &worker=r.keep(owner.invokeWorker(*owner.sourceCompiler,args.subspan(0,1)));
        args[0]=*vm.global;
        args[1]=undef;
        V result=vm.invokeWorker(worker,args);
        if(!isFix(result)||!modules.contains(integer(result)))
            throw std::logic_error("invalid linked module id");
        return integer(result);
    }
    static V loadJob(VM &vm,V &env,Slots,bool) {
        Roots r(vm.ctx);
        V &reason=r.keep(undef);
        auto &graph=*vm.moduleGraph;
        if(vm.attempt(reason,[&]{
            auto &origin=graph.modules.at(integer(field(env,3)));
            String key(text(field(env,2)));
            if(!key.empty()) key+=U':';
            key+=text(field(env,1));
            auto it=origin.requests.find(key);
            size_t id;
            if(it!=origin.requests.end()) id=it->second.id;
            else {
                id=graph.extend(vm,origin,field(env,1),field(env,2));
                origin.requests[std::move(key)].id=id;
            }
            field(env,1)=fix(id);
        })) return importJob(vm,env,{},false);
        vm.reject(field(env,0),reason);
        return undef;
    }
    V request(VM &vm,Module &origin,V specifier,V attributes,bool deferred) {
        Roots r(vm.ctx);
        V &input=r.keep(specifier), &opts=r.keep(attributes);
        V &promise=r.keep(vm.object(Type::Promise));
        V &reason=r.keep(undef);
        if(!vm.attempt(reason,[&]{
            V &name=r.keep(vm.stringOf(input));
            String attribute=options(vm,opts);
            String key=attribute;
            if(!key.empty()) key+=U':';
            key+=text(name);
            auto it=origin.requests.find(key);
            if(it==origin.requests.end()) {
                Text spec=text(name);
                bool local=spec.starts_with(U".")||spec.starts_with(U"/")||spec.starts_with(U"file://");
                if(!local&&!attribute.empty())
                    throw GuestError(ErrorKind::Type,"invalid host import attributes");
                V &kind=r.keep(vm.string(attribute));
                V env=vm.ctx->vector(6);
                field(env,0)=promise;
                field(env,1)=name;
                field(env,2)=kind;
                field(env,3)=fix(origin.id);
                field(env,4)=boolean(deferred);
                vm.queueTask(vm.capture(local?loadJob:importBuiltin,env,0));
                return;
            }
            auto &request=it->second;
            if(!request.error.empty()) throw GuestError(request.kind,request.error);
            V env=vm.ctx->vector(6);
            field(env,0)=promise;
            field(env,1)=request.builtin?name:fix(request.id);
            field(env,4)=boolean(deferred);
            vm.queueTask(vm.capture(request.builtin?importBuiltin:importJob,env,0));
        })) vm.reject(promise,reason);
        return promise;
    }
};

V VM::moduleOperation(Op op,Slots args) {
    if(op==Op::ModuleSource) return ModuleGraph::importSource(*this,args);
    // A Script captures its invocation's hook, whereas direct eval
    // inherits its caller's module referrer.
    if(op==Op::DynamicImport&&args.size()==5&&callable(args[4]))
        return call(args[4],undef,args.subspan(1,2));
    if(op==Op::DynamicImport&&agent.importModule&&args.size()==5)
        return agent.primary->call(*agent.importModule,undef,args.subspan(1));
    if(!moduleGraph) moduleGraph=std::make_shared<ModuleGraph>();
    auto &graph=*moduleGraph;
    if(op==Op::ModuleRecord) {
        graph.add(*this,args);
        return undef;
    }
    if(op==Op::LinkedModule) return *graph.modules.at(integer(args[0])).ns;
    if(op==Op::DeferredModule) return graph.deferred(*this,graph.modules.at(integer(args[0])));
    if(op==Op::DynamicImport) {
        auto &origin=graph.modules[integer(args[0])];
        if(!origin.descriptor&&!agent.entryPath.empty()&&!origin.ns) {
            // eval, Function, and fresh realms can import before this
            // realm has linked a file. Reserve the source script's ID
            // so later extensions have a stable referrer of their own.
            Roots roots(ctx);
            V &path=roots.keep(string(agent.entryPath));
            V &kind=roots.keep(ascii("script"));
            V record=ctx->vector(3);
            field(record,0)=args[0];
            field(record,1)=path;
            field(record,2)=kind;
            origin.id=integer(args[0]);
            origin.descriptor=ModuleGraph::hold(*this,record);
        }
        return graph.request(*this,origin,args[1],args[2],args.size()>3&&args[3]==yes);
    }
    auto &m=graph.modules.at(integer(args[0]));
    graph.entry=&graph.evaluate(*this,m);
    if(graph.entry->status==ModuleGraph::Module::Failed) throw Signal{fix(0),*graph.entry->error};
    return undef;
}
V VM::resolveModule(V ns) {
    auto &graph=*moduleGraph;
    auto &m=graph.modules.at(integer(field(ns,Payload)));
    ModuleGraph::Seen seen;
    if(!graph.readyForSync(m,seen))
        throw GuestError(ErrorKind::Type,"module is not ready for synchronous evaluation");
    auto &root=graph.evaluate(*this,m);
    if(root.status==ModuleGraph::Module::Failed) throw Signal{fix(0),*root.error};
    ns=*m.deferred;
    field(ns,Payload)=undef;
    int id=restrictedShape(shapeIndex(field(ns,ShapeId)),NonExtensible);
    changeLayout(ns,shapes[id].tag);
    return ns;
}
void VM::finishModules() {
    if(!moduleGraph||!moduleGraph->entry) return;
    auto &m=*moduleGraph->entry;
    if(m.status==ModuleGraph::Module::Failed) throw Signal{fix(0),*m.error};
    if(m.status!=ModuleGraph::Module::Done)
        throw GuestError(ErrorKind::Error,"unsettled top-level await");
}
} // namespace js

namespace js {
extern "C" const Modules scheme_js_modules{
    [](VM &vm,Text name,bool ns){ return vm.nodeModule(name,ns); },
    [](VM &vm,Op op,Slots args){ return vm.moduleOperation(op,args); },
    [](VM &vm,V source){ return vm.parseJsonModule(source); },
    [](VM &vm,V source){ return vm.bytesModule(source); },
    [](VM &vm,V ns){ return vm.resolveModule(ns); },
    [](VM &vm){ vm.finishModules(); },
    node::initWorker,
    [](VM &vm){ vm.installRealmHost(); },
    node::startAgent
};
}
