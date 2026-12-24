const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),schema=JSON.parse(fs.readFileSync(path.join(root,'remote-ui-schema.json')));
class Element {
 constructor(tag){this.tag=tag;this.children=[];this.attrs={};this.events={};this.dataset={};this.value='';}
 append(...x){this.children.push(...x)} replaceChildren(...x){this.children=x}
 setAttribute(k,v){this.attrs[k]=v} addEventListener(k,v){this.events[k]=v}
}
const nodes=Object.fromEntries(['status','sections','controls','title','section-title'].map(k=>[k,new Element(k)]));
const writes=[];let callback;
const api={component:'fx1',getParam:async()=>null,setParam:(...x)=>writes.push(x),onParamChange:f=>callback=f};
const ctx={window:{schwungRemote:api},document:{body:new Element('body'),getElementById:k=>nodes[k],createElement:k=>new Element(k)},fetch:async()=>({json:async()=>schema}),Map,Date,Number,Math,String,Promise};
vm.runInNewContext(fs.readFileSync(path.join(root,'remote-ui.js'),'utf8'),ctx);
setImmediate(()=>{
 assert.equal(nodes.title.textContent,schema.title);
 assert(nodes.sections.children.length>0);
 for(let i=0;i<nodes.sections.children.length;i++){
   nodes.sections.children[i].onclick();
   assert(nodes.controls.children.length>0&&nodes.controls.children.length<=8);
   for(const card of nodes.controls.children){
     const [label,out,input]=card.children;assert(label.textContent);
     if(input.disabled)continue;
     input.value=input.tag==='select'?'1':String(input.min);
     input.events.input();assert(writes.at(-1)[0].startsWith('fx1:'));
     callback({[writes.at(-1)[0]]:writes.at(-1)[1]});
   }
 }
 console.log(schema.title+' remote UI sections and bridge passed');
});
