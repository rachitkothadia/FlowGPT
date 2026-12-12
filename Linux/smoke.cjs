const assert = require('node:assert/strict');
const {setTimeout:sleep}=require('node:timers/promises');
const fs=require('node:fs/promises');
const {app}=require('electron');

module.exports=async ({openConnection,invoke,toggle,main,tray,history,settings,clipboard,shortcut,reportPath}) => {
  const checks={};
  const check=(name,test)=>{checks[name]=Boolean(test);assert.ok(test,name);};
  try {
    check('windowRenders',await main.webContents.executeJavaScript("document.querySelector('h1').textContent === 'FlowGPT'"));
    check('trayObjectCreated',tray && !tray.isDestroyed());
    if (process.env.XDG_SESSION_TYPE==='x11') check('x11ShortcutRegistered',shortcut());
    await settings();
    await openConnection();
    check('fixtureReady',(await invoke('state')).ready);
    const recording=toggle();
    for (let i=0;i<90;i++) {
      if ((await invoke('state')).recording) break;
      await sleep(100);
    }
    check('recorderActive',(await invoke('state')).recording);
    await sleep(1300);
    void toggle();
    await recording;
    check('historyReceivedTranscript',history()[0]?.text==='नमस्ते English मराठी 🎤');
    check('copiedTranscript',await clipboard.readText()===history()[0]?.text);
    const audio=await invoke('fixtureSignal');
    check('recordedAudioDecodes', audio.signal && audio.duration > 0.5 && audio.energy > 0);
    check('matchingDraftCleared',!(await invoke('state')).text);
    main.close();
    check('windowHidesWithBackgroundEnabled',!main.isVisible() && !main.isDestroyed());
  } finally {
    await fs.writeFile(reportPath,JSON.stringify(checks,null,2));
  }
  app.quit();
};
