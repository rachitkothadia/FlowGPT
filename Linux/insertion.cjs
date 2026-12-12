const { spawn } = require('node:child_process');
const path = require('node:path');

function run(mode, token, text) {
  const executable=path.join(__dirname,'generated','insert').replace('app.asar/','app.asar.unpacked/');
  return new Promise(resolve => {
    const child=spawn(executable,[mode,String(process.pid),...(token ? [token] : [])],{stdio:['pipe','pipe','ignore']});
    let output='';
    const timer=setTimeout(()=>{child.kill();resolve(null);},1400);
    child.stdout.setEncoding('utf8');
    child.stdout.on('data',value=>{if (output.length<128) output+=value;});
    child.stdin.on('error',()=>{});
    child.on('error',()=>{clearTimeout(timer);resolve(null);});
    child.on('close',code=>{clearTimeout(timer);resolve(code===0 ? output.trim() : null);});
    child.stdin.end(text);
  });
}

async function capture() {
  const token=await run('capture');
  return /^[a-f0-9]{64}$/.test(token || '') ? token : null;
}

async function insert(token,text) {
  return token !== null && await run('insert',token,text) !== null;
}

module.exports={capture,insert};
