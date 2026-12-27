import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const packages = {};

for (const entry of fs.readdirSync(root, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
  if (!entry.isDirectory() || entry.name.startsWith('.')) continue;
  const manifestPath = path.join(root, entry.name, 'zpm.json');
  if (!fs.existsSync(manifestPath)) continue;

  const mf = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
  const name = mf.name || entry.name;
  packages[name] = {
    name,
    version: mf.version,
    description: mf.description || '',
    author: mf.author || null,
    license: mf.license || 'MIT',
    repository: mf.repository || {
      type: 'git',
      url: 'https://github.com/zera-language/packages.git',
      directory: entry.name,
    },
    homepage: mf.homepage || 'https://zera-language.github.io',
    documentation: mf.documentation || `https://zera-language.github.io/packages/${name}`,
    zera: mf.zera || { version: '>=1.0.0' },
    ...(mf.build ? { build: mf.build } : {}),
    dependencies: mf.dependencies || {},
  };
}

const index = {
  registryVersion: 1,
  repository: 'https://github.com/zera-language/packages',
  generatedAt: new Date().toISOString(),
  packages,
};

fs.writeFileSync(path.join(root, 'index.json'), JSON.stringify(index, null, 2) + '\n');
console.log(`[packages:index] Generated index.json (${Object.keys(packages).length} package(s)).`);
