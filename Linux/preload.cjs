const { contextBridge, ipcRenderer } = require('electron');
contextBridge.exposeInMainWorld('flow', {
  command: (action, value) => ipcRenderer.invoke('command', action, value),
  onState: callback => ipcRenderer.on('state', (_event, value) => callback(value))
});
