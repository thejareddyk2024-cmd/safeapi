const { spawnSync } = require('node:child_process');
const { existsSync } = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
const env = { ...process.env };
if (process.platform === 'win32') {
  for (const key of Object.keys(env)) if (key.toLowerCase() === 'path') delete env[key];
  env.PATH = [path.dirname(process.execPath), 'C:/Program Files/CMake/bin', 'C:/Program Files/CodeBlocks/MinGW/bin', process.env.PATH || process.env.Path || ''].join(';');
}
const commands = process.argv[2] === 'test'
  ? [['ctest', '--test-dir', 'build', '--output-on-failure']]
  : [['cmake', '-S', '.', '-B', 'build', ...(!existsSync(path.join(root, 'build/CMakeCache.txt')) && process.platform === 'win32' && existsSync('C:/Program Files/CodeBlocks/MinGW/bin/g++.exe') ? ['-G', 'MinGW Makefiles'] : [])], ['cmake', '--build', 'build', '-j', '4']];
for (const [command, ...args] of commands) {
  const result = spawnSync(command, args, { cwd: root, env, stdio: 'inherit' });
  if (result.error) console.error(result.error.message);
  if (result.status !== 0) process.exit(result.status || 1);
}
