const { app, BrowserWindow, Menu, Tray, nativeImage, globalShortcut, Notification, clipboard, ipcMain,
  session, dialog, powerMonitor } = require('electron');
const { readFileSync, mkdirSync, existsSync } = require('node:fs');
const fs = require('node:fs/promises');
const path = require('node:path');
const { xdg, readJSON, writePrivate } = require('./desktop.cjs');
const { dictate } = require('./session.cjs');
const insertion = require('./insertion.cjs');
const { randomUUID } = require('node:crypto');

const domain = 'https://chatgpt.com';
const smoke = process.argv.includes('--smoke-test');
const reportPath = process.env.FLOWGPT_SMOKE_REPORT;
if (smoke && (app.isPackaged ? !path.isAbsolute(reportPath || '') : !reportPath)) app.exit(1);
const dirs = xdg();
const profile = path.join(dirs.data,'browser');
for (const folder of [profile,dirs.config,dirs.state,dirs.cache]) mkdirSync(folder,{recursive:true,mode:0o700});
app.setName('FlowGPT');
app.setDesktopName('flowgpt.desktop');
app.setPath('userData',profile);
app.setPath('sessionData',profile);
app.setPath('cache',dirs.cache);
app.setPath('logs',dirs.state);
app.commandLine.appendSwitch('disk-cache-dir',path.join(dirs.cache,'chromium'));
if (process.env.XDG_SESSION_TYPE === 'wayland') app.commandLine.appendSwitch('enable-features','GlobalShortcutsPortal');
app.commandLine.appendSwitch('autoplay-policy','no-user-gesture-required');
if (smoke) app.commandLine.appendSwitch('use-fake-device-for-media-stream');

const assets = name => path.join(__dirname,'generated',name);
const audio = readFileSync(assets('audio.js'),'utf8');
const driver = readFileSync(assets('driver.js'),'utf8');
const configFile = path.join(dirs.config,'settings.json');
const historyFile = path.join(dirs.data,'history.json');
const desktopFile = path.join(path.dirname(dirs.config),'autostart','flowgpt.desktop');
const shortcuts = ['Control+Alt+Space','Control+Shift+Space','Control+Alt+D'];
const defaults = { shortcut:shortcuts[0], microphone:false, background:false, login:false };
const validSettings = value => value && shortcuts.includes(value.shortcut) &&
  ['microphone','background','login'].every(key => typeof value[key] === 'boolean');

let main, connection, tray, active, settings=defaults, history=[], status={phase:'idle',message:'Ready'};
let shortcutAvailable=false, launchError='', quitting=false, settingPending=false;
let invokeGeneration=0, connectionLoad, fixtureProtocolInstalled=false;
let authPopup;
const secure = { sandbox:true, contextIsolation:true, nodeIntegration:false, webSecurity:true };
const authHosts = new Set(['chatgpt.com','auth.openai.com','auth0.openai.com','accounts.google.com',
  'login.live.com','login.microsoftonline.com','appleid.apple.com','account.apple.com']);
function allowedURL(value) {
  try {
    const url = new URL(value);
    return url.protocol === 'https:' && authHosts.has(url.hostname) && !url.port && !url.username && !url.password;
  } catch { return false; }
}

function publish(next=status) {
  status=next;
  if (main && !main.isDestroyed()) main.webContents.send('state',{
    ...status, settings, history, shortcutAvailable, tray:Boolean(tray), launchError
  });
}

function showMain() {
  main.show();
  main.focus();
  publish();
}

function canRequestAudio(contents, details, types) {
  return contents === connection?.webContents && settings.microphone && Boolean(active) &&
    details.isMainFrame === true && new URL(contents.getURL()).origin === domain &&
    (!types || (types.length > 0 && types.every(type => type === 'audio')));
}

async function openConnection(show = true) {
  if (active) return;
  if (connection && !connection.isDestroyed()) {
    if (show && !smoke) (authPopup || connection).show();
    if (connectionLoad) return connectionLoad;
    if (!connection.webContents.getURL()) return loadConnection(connection);
    return;
  }
  const partition=session.fromPartition(smoke ? 'flowgpt-fixture' : 'persist:chatgpt');
  partition.setPermissionRequestHandler((contents, permission, respond, details) => {
    let allowed=false;
    try { allowed=permission === 'media' && canRequestAudio(contents,details,details.mediaTypes); } catch {}
    respond(allowed);
  });
  partition.setPermissionCheckHandler((contents, permission, origin, details) => {
    try {
      return permission === 'media' && origin === domain && details.mediaType === 'audio' &&
        canRequestAudio(contents,details);
    } catch { return false; }
  });
  if (smoke && !fixtureProtocolInstalled) {
    partition.protocol.handle('https', require('./auth-fixture.cjs')(assets('fixture.html')));
    fixtureProtocolInstalled=true;
  }

  connection=new BrowserWindow({title:'Connect ChatGPT',width:1000,height:720,show:show && !smoke,
    icon:assets('icon.png'),webPreferences:{...secure,session:partition,backgroundThrottling:false}});
  const contents=connection.webContents;
  guardTopLevelNavigation(contents);
  contents.setWindowOpenHandler(({url}) => {
    if (active || authPopup || !allowedURL(contents.getURL()) ||
        (url !== 'about:blank' && !allowedURL(url))) return {action:'deny'};
    return {
      action:'allow',
      overrideBrowserWindowOptions:{
        parent:connection, show:!smoke, width:650, height:720,
        webPreferences:{...secure,session:partition,backgroundThrottling:false}
      }
    };
  });
  contents.on('did-create-window', popup => {
    authPopup=popup;
    guardTopLevelNavigation(popup.webContents);
    popup.webContents.setWindowOpenHandler(() => ({action:'deny'}));
    popup.on('closed', () => { if (authPopup === popup) authPopup=null; });
  });
  contents.on('did-start-navigation', details => {
    if (details.isMainFrame && !details.isSameDocument) invokeGeneration++;
  });
  contents.on('render-process-gone',() => {
    active?.abort.abort();
    if (connection && !connection.isDestroyed()) connection.destroy();
  });
  connection.on('close',event => {
    if (!quitting) { event.preventDefault(); connection.hide(); }
  });
  connection.on('closed',() => {
    authPopup?.destroy();
    connection=null;
    invokeGeneration++;
  });
  await loadConnection(connection);
}

function guardTopLevelNavigation(contents) {
  for (const event of ['will-navigate','will-redirect']) {
    contents.on(event, details => {
      if (details.isMainFrame !== false && !allowedURL(details.url)) details.preventDefault();
    });
  }
}

function loadConnection(window) {
  const contents=window.webContents;
  const started=performance.now();
  let timeout;
  window.setTitle('Connecting to ChatGPT…');
  connectionLoad=Promise.race([
    window.loadURL(smoke ? domain+'/fixture-sign-in' : domain+'/'),
    new Promise((_,reject) => { timeout=setTimeout(() => reject(Error('ChatGPT connection timed out.')),20000); })
  ]).then(() => {
    if (!window.isDestroyed()) window.setTitle('Connect ChatGPT');
    if (smoke) console.log('Fixture connection loaded in '+Math.round(performance.now()-started)+' ms');
  }).catch(error => {
    if (!window.isDestroyed()) {
      contents.stop();
      window.destroy();
    }
    if (smoke) throw error;
    publish({phase:'error',message:'ChatGPT could not load. Click Connect ChatGPT to retry.'});
    notify(status.message);
  }).finally(() => {
    clearTimeout(timeout);
    connectionLoad=null;
  });
  return connectionLoad;
}

async function invoke(action, expected='') {
  const contents=connection?.webContents;
  if (!contents || contents.isDestroyed() || new URL(contents.getURL()).origin !== domain) {
    throw Error('Open Connect ChatGPT and finish signing in.');
  }
  const generation=invokeGeneration;
  const script=`(async () => {
    if(location.origin !== ${JSON.stringify(domain)} || window.top !== window) throw Error('Connection changed');
    ${audio}
    const invoke = ${driver.trim().replace(/;$/, '')};
    return await invoke(${JSON.stringify(action)}, ${JSON.stringify(expected)});
  })()`;
  let timer;
  try {
    const result=await Promise.race([
      contents.executeJavaScript(script,true),
      new Promise((_,reject) => {timer=setTimeout(() => {
        if (connection?.webContents === contents) connection.destroy();
        reject(Error('ChatGPT stopped responding. Reopen the connection.'));
      },8000);})
    ]);
    if (generation !== invokeGeneration) throw Error('The ChatGPT page changed.');
    if (!result || result.error) throw Error(result?.error || 'ChatGPT did not return a result.');
    return result;
  } finally { clearTimeout(timer); }
}

async function save(text) {
  const next=[{id:randomUUID(),text,at:Date.now()},...history].slice(0,100);
  await writePrivate(historyFile, JSON.stringify(next));
  history=next;
}

function trayMenu() {
  tray?.setContextMenu(Menu.buildFromTemplate([
    {label:'Open FlowGPT',click:showMain},
    {label:'Start / finish dictation',click:toggle},
    {label:'Connect ChatGPT',click:() => void openConnection().catch(failure)},
    {type:'separator'},
    {label:'Quit FlowGPT',click:() => app.quit()}
  ]));
}

function failure(error) {
  publish({phase:'error',message:error.message || 'The operation failed.'});
}

function notify(message) {
  if (!smoke && !main.isVisible() && Notification.isSupported()) {
    const notice=new Notification({title:'FlowGPT',body:message,icon:assets('icon.png')});
    notice.on('click',showMain);
    notice.show();
  }
}

function toggle() {
  if (active) { active.stop=true; return active.done; }
  if (launchError || !settings.microphone || !connection || authPopup) {
    showMain();
    publish({phase:'error',message:launchError || (authPopup ? 'Finish signing in to ChatGPT first.' : 'Enable microphone and open Connect ChatGPT first.')});
    return Promise.resolve();
  }
  const target = smoke ? Promise.resolve(null) : insertion.capture();
  const job={stop:false,abort:new AbortController()};
  active=job;
  publish({phase:'starting',message:'Starting microphone…'});
  job.done=dictate({invoke,stop:() => job.stop,signal:job.abort.signal,
    update:publish,save,insert:async text => insertion.insert(await target,text),copy:async text => {
      await clipboard.writeText(text);
      if (await clipboard.readText() !== text) throw Error('Clipboard write was not delivered.');
    }})
    .then(result => {
      if (result.draftKept) result.message+=' Clear the ChatGPT draft before the next recording.';
      publish(result); notify(result.message);
    })
    .catch(error => { failure(error); notify(status.message); })
    .finally(() => {if (active===job) active=null;});
  return job.done;
}

function registerShortcut() {
  globalShortcut.unregisterAll();
  shortcutAvailable=globalShortcut.register(settings.shortcut,toggle);
}

async function updateSettings(value) {
  if (launchError || active || settingPending || !validSettings(value)) return;
  settingPending=true;
  try {
    const next={...value};
    if (next.login !== settings.login) {
      if (next.login) {
        const executable=process.env.APPIMAGE || process.execPath;
        if (!app.isPackaged || !path.isAbsolute(executable) || !existsSync(executable) || /[\r\n]/.test(executable)) {
          throw Error('Install FlowGPT before enabling launch at login.');
        }
        const escaped=executable.replace(/[%]/g,'%%').replace(/[\\"$`]/g,'\\$&');
        await writePrivate(desktopFile,`[Desktop Entry]\nType=Application\nName=FlowGPT\nExec="${escaped}" --background\nTerminal=false\n`);
      } else await fs.rm(desktopFile,{force:true});
    }
    const shortcutChanged=next.shortcut !== settings.shortcut;
    await writePrivate(configFile,JSON.stringify(next));
    settings=next;
    if (shortcutChanged) registerShortcut();
    publish();
  } finally { settingPending=false; }
}

async function start() {
  try {
    settings=await readJSON(configFile,defaults,validSettings);
    history=await readJSON(historyFile,[],value => Array.isArray(value) && value.length <= 100 &&
      value.every(item => item && typeof item.id==='string' && typeof item.text==='string' && Number.isFinite(item.at)));
  } catch (error) { launchError=error.message; }
  Menu.setApplicationMenu(null);
  main=new BrowserWindow({title:'FlowGPT',width:760,height:640,minWidth:560,minHeight:480,show:false,
    icon:assets('icon.png'),webPreferences:{...secure,preload:path.join(__dirname,'preload.cjs')}});
  main.webContents.setWindowOpenHandler(() => ({action:'deny'}));
  main.webContents.on('will-navigate',e => e.preventDefault());
  main.on('closed', () => app.quit());
  main.on('close', e => {
    if (!quitting && active) { e.preventDefault(); notify('Finish or cancel dictation before closing.'); return; }
    if (!quitting && settings.background && tray) { e.preventDefault(); main.hide(); }
  });
  main.webContents.on('did-finish-load',() => publish());
  ipcMain.handle('command',async (event,action,value) => {
    if (event.sender!==main.webContents || event.senderFrame!==main.webContents.mainFrame) return;
    try {
      if (action==='connect') await openConnection();
      else if (action==='toggle') void toggle();
      else if (action==='cancel') active?.abort.abort();
      else if (action==='settings') await updateSettings(value);
      else if (action==='copy') {
        const entry=history.find(item => item.id===value);
        if (entry) await clipboard.writeText(entry.text);
      }
      else if (action==='quit') app.quit();
      else if (action==='state') publish();
    } catch (error) {failure(error);}
  });
  try {
    tray=new Tray(nativeImage.createFromPath(assets('icon.png')).resize({width:24,height:24}));
    tray.setToolTip('FlowGPT');trayMenu();
  } catch {tray=null;}
  registerShortcut();
  powerMonitor.on('suspend',() => active?.abort.abort());
  await main.loadFile(path.join(__dirname,'index.html'));
  if (!smoke) void openConnection(false).catch(failure);
  if (!process.argv.includes('--background') || !tray || !settings.background) showMain();
  if (smoke) await require('./smoke.cjs')({connection:() => connection, authPopup:() => authPopup, invoke, main, tray, history:() => history, settings:() => settings, dictationActive:() => Boolean(active),
    clipboard,shortcut:() => shortcutAvailable,reportPath});
}

if (!app.requestSingleInstanceLock()) app.quit();
else {
  app.on('second-instance',(_event, args) => {
    if (!main || main.isDestroyed()) return;
    if (args.includes('--toggle')) void toggle();
    else showMain();
  });
  app.on('window-all-closed',() => app.quit());
  app.on('before-quit',event => {
    if (active && !quitting) {
      event.preventDefault();
      quitting=true;
      active.abort.abort();
      void active.done.finally(() => app.quit());
      return;
    }
    quitting=true;
    globalShortcut.unregisterAll();
    tray?.destroy();
    tray=null;
  });
  app.whenReady().then(start).catch(error => {
    if (smoke) { console.error(error);app.exit(1); }
    else { dialog.showErrorBox('FlowGPT could not start',error.message);app.exit(1); }
  });
}
