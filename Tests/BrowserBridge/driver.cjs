const {readFileSync}=require('node:fs');
const vm=require('node:vm');
const assert=require('node:assert/strict');
const swift=readFileSync('Sources/FlowApp/ChatGPTBrowser.swift','utf8');
const script=swift.split('static let script = #"""')[1].split('"""#')[0];
const windows=readFileSync('Windows/Bridge/driver.js','utf8');
let count=0;
async function run(platform,action,{labels=['Dictate'],text='',extraEditor=false}={}) {
 const clicks=[]; const listeners={};let response;
 const buttons=labels.map(label=>({disabled:false,getClientRects:()=>[1],getAttribute:k=>k==='aria-label'?label:null,click:()=>clicks.push(label)}));
 const editor={tagName:'DIV',innerText:text,getClientRects:()=>[1]};
 const document={querySelector:()=>editor,querySelectorAll:selector=>selector==='button'?buttons:selector==='button,a'?[]:extraEditor?[editor,{innerText:'unrelated'}]:[editor]};
 const context={document,action,expected:'',location:{origin:'https://chatgpt.com'},window:{},Event:class{}};
 context.window.top=context.window;
 context.window.chrome={webview:{addEventListener:(name,fn)=>listeners[name]=fn,postMessage:value=>response=value.result}};
 if(platform==='mac')response=await vm.runInNewContext(`(async()=>{${script}})()`,context);
 else {vm.runInNewContext(windows,context);await listeners.message({data:{type:'flow-request',id:1,action}});}
 return {response,clicks};
}
(async()=>{
 for(const platform of ['mac','windows']) {
  const state=(await run(platform,'state',{labels:['Dictate','Stop dictation'],extraEditor:true})).response;
  assert.equal(state.recording,true);assert.equal(state.ready,false);count++;
  assert.equal((await run(platform,'state',{labels:['Submit dictation']})).response.recording,true);count++;
  assert.deepEqual((await run(platform,'stop',{labels:['Submit dictation']})).clicks,['Submit dictation']);count++;
  assert.equal((await run(platform,'state',{text:'  literal\n1. unchanged  '})).response.text,'  literal\n1. unchanged  ');count++;
  assert.equal((await run(platform,'state',{labels:['Dictate message'],extraEditor:true})).response.ready,true);count++;
  assert.equal((await run(platform,'stop',{labels:['Send message']})).clicks.length,0);count++;
  assert.equal((await run(platform,'stop',{labels:['Stop dictation','Stop dictation']})).clicks.length,0);count++;
 }
 console.log(`${count} browser driver regressions passed (Mac + Windows)`);
})().catch(e=>{console.error(e);process.exitCode=1});
