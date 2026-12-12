const byId = id => document.getElementById(id);
for (const action of ['connect','toggle','cancel','quit']) {
  byId(action).addEventListener('click', () => void window.flow.command(action));
}
const settingsKeys=['shortcut','microphone','background','login'];
for (const key of settingsKeys) {
  byId(key).addEventListener('change',() => {
    const settings=Object.fromEntries(settingsKeys.map(id => {
      const input=byId(id);
      return [id,input.type==='checkbox' ? input.checked : input.value];
    }));
    void window.flow.command('settings',settings);
  });
}
let entries;
window.flow.onState(state => {
  const busy=['starting','recording','finishing'].includes(state.phase);
  byId('toggle').textContent=busy ? 'Finish dictation' : 'Start dictation';
  byId('toggle').disabled=state.phase==='finishing' || Boolean(state.launchError);
  byId('cancel').hidden=!busy;
  byId('connect').disabled=busy;
  byId('status').textContent=state.launchError || state.message || (busy ? 'Listening…' : 'Ready');
  byId('preview').textContent=state.preview || '';
  byId('shortcut-status').textContent=state.shortcutAvailable ? 'Shortcut registered. Uses focused input when available.' :
    'Global shortcut is unavailable here. Use the window, tray, or a desktop shortcut.';
  for (const key of settingsKeys) {
    const input=byId(key);
    input.disabled=busy || Boolean(state.launchError) || (key==='background' && !state.tray);
    if (input.type==='checkbox') input.checked=state.settings[key];
    else input.value=state.settings[key];
  }
  const signature=state.history.map(item=>item.id).join(',');
  if (signature===entries) return;
  entries=signature;
  const rows=state.history.map(item=>{
    const row=document.createElement('article');
    const text=document.createElement('p');
    const copy=document.createElement('button');
    text.textContent=item.text;
    copy.textContent='Copy';
    copy.addEventListener('click',()=>void window.flow.command('copy',item.id));
    row.append(text,copy);
    return row;
  });
  byId('history').replaceChildren(...rows);
});
void window.flow.command('state');
