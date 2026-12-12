const fs = require('node:fs/promises');
const path = require('node:path');
const os = require('node:os');
const { randomUUID } = require('node:crypto');

function xdg(env = process.env, home = os.homedir()) {
  const root = (key, fallback) => path.join(path.isAbsolute(env[key] || '') ? env[key] : path.join(home,fallback),'flowgpt');
  return { config:root('XDG_CONFIG_HOME','.config'), data:root('XDG_DATA_HOME','.local/share'),
    cache:root('XDG_CACHE_HOME','.cache'), state:root('XDG_STATE_HOME','.local/state') };
}

async function readJSON(file, fallback, validate) {
  try {
    const value = JSON.parse(await fs.readFile(file,'utf8'));
    if (!validate(value)) throw Error('Unexpected file format');
    return value;
  } catch (error) {
    if (error.code === 'ENOENT') return fallback;
    throw Error(`Cannot read ${path.basename(file)}. Existing data was preserved.`, {cause:error});
  }
}

async function writePrivate(file, content) {
  await fs.mkdir(path.dirname(file), {recursive:true,mode:0o700});
  const temp = `${file}.${randomUUID()}.tmp`;
  try {
    await fs.writeFile(temp, content, {mode:0o600,flag:'wx'});
    await fs.rename(temp, file);
  } finally { await fs.rm(temp, {force:true}); }
}

module.exports = { xdg, readJSON, writePrivate };
