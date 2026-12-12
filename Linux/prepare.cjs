// Keep the shipped ChatGPT commands and microphone pipeline in sync with WebView2.
const fs = require('node:fs');
const path = require('node:path');
const zlib = require('node:zlib');
const source = path.join(__dirname, '../Windows/Bridge');
const output = path.join(__dirname, 'generated');
fs.mkdirSync(output, {recursive:true});
fs.copyFileSync(path.join(source,'audio.js'),path.join(output,'audio.js'));
const fixture = fs.readFileSync(path.join(source,'fixture.html'),'utf8');
fs.writeFileSync(path.join(output,'fixture.html'), fixture.replace('window.chrome.webview.addEventListener', 'window.chrome?.webview?.addEventListener'));
const driver = fs.readFileSync(path.join(source,'driver.js'),'utf8');
const transport = "  window.chrome.webview.addEventListener('message',";
const boundary = driver.indexOf(transport);
if (boundary < 0) throw Error('WebView2 bridge changed; update the Linux adapter.');
fs.writeFileSync(path.join(output,'driver.js'), driver.slice(0,boundary) + '  return action;\n})();\n');

// Draw the existing five-bar waveform into a transparent PNG for the tray and packages.
const size = 256;
const rows = Buffer.alloc(size * (size * 4 + 1));
[80,144,208,144,80].forEach((height, i) => {
  for (let y=(size-height)/2; y<(size+height)/2; y++)
    for (let x=32+i*40; x<56+i*40; x++)
      rows.writeUInt32BE(0x548b78ff,y*(size*4+1)+1+x*4);
});
function chunk(type, data) {
  const name = Buffer.from(type);
  let crc = 0xffffffff;
  for (const value of Buffer.concat([name,data])) {
    crc ^= value;
    for (let i=0;i<8;i++) crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
  }
  const header = Buffer.alloc(8), checksum = Buffer.alloc(4);
  header.writeUInt32BE(data.length);
  name.copy(header,4);
  checksum.writeUInt32BE((crc ^ 0xffffffff) >>> 0);
  return Buffer.concat([header,data,checksum]);
}
const dimensions = Buffer.alloc(13);
dimensions.writeUInt32BE(size);
dimensions.writeUInt32BE(size,4);
dimensions[8]=8;
dimensions[9]=6;
fs.writeFileSync(path.join(output,'icon.png'),Buffer.concat([
  Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',dimensions),
  chunk('IDAT',zlib.deflateSync(rows)),chunk('IEND',Buffer.alloc(0))
]));
