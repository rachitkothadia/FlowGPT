const assert = require('node:assert/strict');
const {setTimeout:sleep}=require('node:timers/promises');
const fs=require('node:fs/promises');
const {app}=require('electron');

async function waitFor(description, condition) {
  for (let attempt=0; attempt<100; attempt++) {
    if (await condition()) return;
    await sleep(100);
  }
  assert.fail('Timed out: ' + description);
}

function click(contents, selector) {
  return contents.executeJavaScript(`document.querySelector(${JSON.stringify(selector)}).click(); void 0`, true);
}

async function at(window, pathname) {
  if (!window || window.isDestroyed()) return false;
  const contents=window.webContents;
  return !contents.isLoadingMainFrame() && new URL(contents.getURL() || 'about:blank').pathname === pathname;
}

module.exports=async ({connection,authPopup,invoke,main,tray,history,settings,dictationActive,clipboard,shortcut,reportPath}) => {
  const checks={};
  const check=(name,test)=>{checks[name]=Boolean(test);assert.ok(test,name);};
  try {
    check('windowRenders',await main.webContents.executeJavaScript("document.querySelector('h1').textContent === 'FlowGPT'"));
    check('trayObjectCreated',tray && !tray.isDestroyed());
    if (process.env.XDG_SESSION_TYPE==='x11') check('x11ShortcutRegistered',shortcut());
    const ui=main.webContents;
    await click(ui, '#microphone');
    await waitFor('microphone setting accepted', () => settings().microphone);
    await click(ui, '#background');
    await waitFor('background setting accepted', () => settings().background);
    await click(ui, '#connect');
    await waitFor('Connect ChatGPT opens the sign-in page', () => at(connection(), '/fixture-sign-in'));
    check('connectButton',true);
    const browser=connection().webContents;
    await click(browser, '#sign-in');
    await waitFor('Continue to sign in opens auth page', () => at(connection(), '/fixture-continue'));
    check('signInLink',true);
    await click(browser, '#continue');
    await waitFor('Continue POST follows redirect', () => at(connection(), '/fixture-provider'));
    check('continueFormAndRedirect',true);
    await click(browser, '#external');
    check('untrustedPopupBlocked',!authPopup() && await at(connection(), '/fixture-provider'));
    await click(browser, '#provider');
    await waitFor('blank popup navigates to provider', () => at(authPopup(), '/fixture-popup'));
    check('providerPopup',true);
    await click(authPopup().webContents, '#confirm');
    await waitFor('popup returns to ChatGPT', async () => !authPopup() && await at(connection(), '/fixture.html'));
    check('providerReturnsToConnection',true);
    check('fixtureReady',(await invoke('state')).ready);
    await click(ui, '#toggle');
    await waitFor('Start dictation starts recording', async () => (await invoke('state')).recording);
    check('recorderActive',true);
    await waitFor('Cancel is visible during recording', () => ui.executeJavaScript("!document.querySelector('#cancel').hidden"));
    await click(ui, '#cancel');
    await waitFor('cancel cleanup completes', () => !dictationActive());
    await waitFor('Cancel dictation stops recording', () => ui.executeJavaScript("document.querySelector('#cancel').hidden"));
    check('cancelButton',!(await invoke('state')).recording && history().length===0);
    await click(ui, '#toggle');
    await waitFor('Start dictation works after cancellation', async () => (await invoke('state')).recording);
    await sleep(1300);
    await click(ui, '#toggle');
    await waitFor('Finish dictation saves history', () => ui.executeJavaScript("Boolean(document.querySelector('#history button'))"));
    await waitFor('clipboard fallback completes', async () => await clipboard.readText()===history()[0]?.text);
    check('historyReceivedTranscript',history()[0]?.text==='नमस्ते English मराठी 🎤');
    check('copiedTranscript',await clipboard.readText()===history()[0]?.text);
    const audio=await invoke('fixtureSignal');
    check('recordedAudioDecodes', audio.signal && audio.duration > 0.5 && audio.energy > 0);
    check('matchingDraftCleared',!(await invoke('state')).text);
    clipboard.clear();
    await click(ui, '#history button');
    await waitFor('History Copy restores transcript', async () => await clipboard.readText()===history()[0]?.text);
    check('historyCopyButton',true);
    await waitFor('dictation cleanup completes', () => !dictationActive());
    main.close();
    check('windowHidesWithBackgroundEnabled',!main.isVisible() && !main.isDestroyed());
  } finally {
    await fs.writeFile(reportPath,JSON.stringify(checks,null,2));
  }
  app.quit();
};
