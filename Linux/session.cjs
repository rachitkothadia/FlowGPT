const { setTimeout: sleep } = require('node:timers/promises');

async function waitFor(read, accept, seconds, signal) {
  const until = performance.now() + seconds * 1000;
  while (performance.now() < until) {
    signal.throwIfAborted();
    const state = await read();
    if (state.audioFailed) throw Error('The microphone buffer filled.');
    if (accept(state)) return state;
    await sleep(100, undefined, { signal });
  }
  throw Error('ChatGPT did not respond in time. Check the connection and try again.');
}

async function dictate({ invoke, stop, signal, update, save, copy, insert = async () => false }) {
  let microphoneStarted = false;
  let recorderStarted = false;
  let completed = false;
  const read = () => invoke('state');
  // A cancellation during a bridge call still runs cleanup after that call settles.
  const command = async (action, expected) => {
    signal.throwIfAborted();
    return invoke(action, expected);
  };
  try {
    let state = await command('state');
    if (state.text) throw Error('Clear the existing ChatGPT draft before recording.');
    if (state.login || !state.ready) throw Error('Open Connect ChatGPT and sign in to a chat with Dictate available.');
    if (!state.temporary) {
      await command('prepare');
      await waitFor(read, s => s.temporary && s.ready && !s.text, 12, signal);
    }
    microphoneStarted = true;
    await command('capture');
    recorderStarted = true;
    await command('start');
    await waitFor(read, s => s.recording && s.audioAttached, 12, signal);
    await command('playAudio');
    while (!stop() && !signal.aborted) {
      state = await read();
      if (state.audioFailed) throw Error('The microphone buffer filled.');
      if (!state.recording) {
        if (state.audioQueued > 0) throw Error('ChatGPT stopped before all microphone audio was delivered.');
        break;
      }
      update({ phase:'recording', preview:state.text, level:state.audioLevel });
      await sleep(100, undefined, {signal});
    }
    update({ phase:'finishing', preview:'' });
    await command('freezeAudio');
    state = await waitFor(read, s => s.audioQueued <= 0, 10, signal);
    if (state.recording) await command('stop');

    let previous = '', lastChanged = 0;
    state = await waitFor(read, s => {
      if (!s.ready || s.recording || s.transcribing || !s.text?.trim()) {
        previous = '';
        return false;
      }
      if (s.text !== previous) {
        previous = s.text;
        lastChanged = performance.now();
      }
      return performance.now() - lastChanged >= 450;
    }, 30, signal);
    signal.throwIfAborted();
    await save(state.text);
    let inserted = false, copyError;
    try { inserted = await insert(state.text); } catch {}
    if (!inserted) {
      try { await copy(state.text); } catch (error) { copyError = error; }
    }
    completed = true;
    await invoke('endAudio').catch(() => {});
    microphoneStarted = false;
    let draftKept = false;
    try { await invoke('discard', state.text); } catch { draftKept = true; }
    if (copyError) return { phase:'error', message:'Clipboard unavailable. Your transcript is saved in History.', draftKept };
    if (inserted) return { phase:'inserted', message:'Inserted into focused field', draftKept };
    return { phase:'copied', message:'Copied to clipboard', draftKept };
  } finally {
    if (!completed && recorderStarted) await invoke('cancel').catch(() => {});
    if (microphoneStarted) await invoke('endAudio').catch(() => {});
  }
}
module.exports = { dictate };
