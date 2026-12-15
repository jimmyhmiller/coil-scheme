import {z} from 'zod';
const address = z.object({street:z.string().min(1), city:z.string(), zip:z.string().regex(/^[0-9]{5}$/)});
const customer = z.object({id:z.number().int().positive(), email:z.string().email(), shipping:address});
const item = z.object({sku:z.string().regex(/^[A-Z]{3}-[0-9]+$/), quantity:z.number().int().min(1).max(20), cents:z.number().int().positive()}).strict();
const order = z.object({
  customer, items: z.array(item).min(1), currency:z.enum(['USD','EUR','CAD']),
  expedited:z.boolean().default(false), note:z.string().max(100).optional()
}).strict().transform(value => ({
  id:value.customer.id,
  total:value.items.reduce((sum,line)=>sum+line.quantity*line.cents,0),
  shipping:value.expedited ? 1200 : 0
}));
const inputs = [];
for(let i=0;i<256;++i) {
  inputs.push(JSON.stringify({
    customer:{id:i+1,email:i%17===0?'bad':'buyer'+i+'@example.org',
      shipping:{street:'10 Market St',city:'Austin',zip:'78701'}},
    items:[{sku:'ABC-'+i,quantity:i%21,cents:500+i},{sku:'XYZ-10',quantity:2,cents:1200}],
    currency:i%3===0?'CAD':'USD',expedited:i%2===0
  }));
}
function batch(n) {
  let accepted=0, total=0, issues=0;
  for(let i=0;i<n;i++) {
    const r=order.safeParse(JSON.parse(inputs[i%inputs.length]));
    if(r.success) {
      accepted++;
      total+=r.data.id+r.data.total+r.data.shipping;
    } else issues+=r.error.issues.length;
  }
  return accepted+' '+issues+' '+total;
}

// Audit the transformed values and complete issue lists outside the timer.
for (const input of inputs) {
  const r = order.safeParse(JSON.parse(input));
  console.log("check " + JSON.stringify(r.success ? r.data : r.error.issues));
}
