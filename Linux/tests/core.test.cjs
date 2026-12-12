const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs/promises');
const os=require('node:os');
const path=require('node:path');
const {xdg,readJSON,writePrivate}=require('../desktop.cjs');
const {dictate}=require('../session.cjs');

test('absolute XDG overrides and relative environment values',()=>{
  const directories=xdg({XDG_CONFIG_HOME:'/custom',XDG_DATA_HOME:'relative'},'/home/example');
  assert.equal(directories.config,'/custom/flowgpt');
  assert.equal(directories.data,'/home/example/.local/share/flowgpt');
});

test('private history is atomic and corrupt input is preserved',async()=>{
  const temp=await fs.mkdtemp(path.join(os.tmpdir(),'flow-history-'));
  try {
    const file=path.join(temp,'data','history.json');
    await writePrivate(file,'["transcript"]');
    assert.equal((await fs.stat(file)).mode & 0o777,0o600);
    assert.deepEqual(await readJSON(file,[],Array.isArray),['transcript']);
    await writePrivate(file,'broken');
    await assert.rejects(readJSON(file,[],Array.isArray),/preserved/);
    assert.equal(await fs.readFile(file,'utf8'),'broken');
  } finally {await fs.rm(temp,{recursive:true,force:true});}
});

test('existing draft never starts the microphone',async()=>{
  const commands=[];
  await assert.rejects(dictate({
    invoke:async action=>{commands.push(action);return {text:'keep me'};},
    signal:new AbortController().signal
  }),/existing ChatGPT draft/);
  assert.deepEqual(commands,['state']);
});

test('final transcript is saved and copied verbatim before cleanup',async()=>{
  let recording=false, finished=false;
  const transcript='  नमस्ते 🌱\nSecond line  ', events=[];
  const result=await dictate({
    signal:new AbortController().signal,stop:()=>true,update:()=>{},
    invoke:async (action,payload)=>{
      events.push(action);
      if (action==='state') return {text:finished ? transcript : '',recording,ready:!recording,
        temporary:true,audioAttached:true,audioQueued:0};
      if (action==='start') recording=true;
      if (action==='stop') {recording=false;finished=true;}
      if (action==='discard') assert.equal(payload,transcript);
      return {};
    },
    save:async text=>{assert.equal(text,transcript);events.push('save');},
    copy:text=>{assert.equal(text,transcript);events.push('copy');}
  });
  assert.equal(result.phase,'copied');
  assert.deepEqual(events.slice(-4),['save','copy','endAudio','discard']);
});
