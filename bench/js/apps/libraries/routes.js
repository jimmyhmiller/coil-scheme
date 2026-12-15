import {match} from 'path-to-regexp';
const route = match('/org/:team/project/:id');
function prepare(i) { return '/org/team'+i+(i%7===0?'/task/':'/project/')+(321+i); }
function work(path) { const m=route(path); return m ? m.params : null; }
function score(result) { return result ? Number(result.id) : 0; }
