#!/usr/bin/env node
// No npm dependencies. Documentation is the source of every tested solution.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const args = process.argv.slice(2);
const options = { only: null, compiler: process.env.CXX || 'g++', checkOnly: false, sanitize: false };
for (let i = 0; i < args.length; ++i) {
  if (args[i] === '--only') options.only = args[++i];
  else if (args[i] === '--compiler') options.compiler = args[++i];
  else if (args[i] === '--check-only') options.checkOnly = true;
  else if (args[i] === '--sanitize') options.sanitize = true;
  else throw new Error(`Unknown option: ${args[i]}`);
}

function requireThat(condition, message) {
  if (!condition) throw new Error(message);
}
const manifest = JSON.parse(fs.readFileSync(path.join(root, 'hot100.json'), 'utf8'));
const allQuestions = manifest.groups.flatMap(group => group.questions);
const expected = new Set(allQuestions.map(question => question.id));
requireThat(manifest.groups.length === 17 && allQuestions.length === 100 && expected.size === 100,
  'Manifest must contain exactly 17 groups and 100 unique questions.');
const solutions = new Map();
for (const [index, group] of manifest.groups.entries()) {
  const name = `${String(index + 1).padStart(2, '0')}_${group.category}.md`;
  const markdown = fs.readFileSync(path.join(root, name), 'utf8').replaceAll('\r\n', '\n');
  const found = [];
  for (const match of markdown.matchAll(/<!-- solution:(\d+) -->\s*```cpp\n([\s\S]*?)\n```/g)) {
    const id = Number(match[1]);
    requireThat(!solutions.has(id), `Duplicate solution ${id}`);
    requireThat(markdown.includes(`<a id="lc-${id}"></a>`), `Missing anchor ${id}`);
    solutions.set(id, match[2]);
    found.push(id);
  }
  requireThat(JSON.stringify(found) === JSON.stringify(group.questions.map(q => q.id)),
    `Question order/coverage differs from official snapshot: ${name}`);
}
requireThat(solutions.size === 100, 'Expected 100 solution blocks.');

// Check relative links and the explicit per-question anchors used in the index.
let linkCount = 0;
for (const name of fs.readdirSync(root).filter(name => name.endsWith('.md'))) {
  const markdown = fs.readFileSync(path.join(root, name), 'utf8')
    .replace(/```[^\n]*\n[\s\S]*?```/g, '')
    .replace(/`[^`\n]*`/g, '');
  for (const match of markdown.matchAll(/\[[^\]\n]*\]\(([^)\n]+)\)/g)) {
    const url = match[1];
    if (/^(https?:|mailto:)/.test(url)) continue;
    const [relative, fragment] = url.split('#');
    const target = path.resolve(root, decodeURIComponent(relative || name));
    requireThat(fs.existsSync(target), `Broken link in ${name}: ${url}`);
    if (fragment?.startsWith('lc-')) {
      requireThat(fs.readFileSync(target, 'utf8').includes(`id="${fragment}"`), `Broken anchor: ${url}`);
    }
    ++linkCount;
  }
}

const casesText = fs.readFileSync(path.join(root, 'tests', 'cases.cpp'), 'utf8').replaceAll('\r\n', '\n');
const cases = new Map();
for (const match of casesText.matchAll(/\/\/ case:(\d+)\n([\s\S]*?)\/\/ endcase/g)) {
  const id = Number(match[1]);
  requireThat(!cases.has(id), `Duplicate tests ${id}`);
  requireThat(match[2].includes(`void test_${id}()`), `Missing test function ${id}`);
  cases.set(id, match[2]);
}
requireThat(cases.size === 100 && [...expected].every(id => cases.has(id)),
  'Each of the 100 questions must have a test block.');
console.log(`Coverage: 17 categories, 100 unique solutions, 100 test blocks; ${linkCount} local links valid.`);

const selected = options.only === null ? [...expected] : options.only.split(',').map(Number);
requireThat(selected.length > 0 && selected.every(id => expected.has(id)), 'Unknown or missing --only question ID.');
requireThat(new Set(selected).size === selected.length, 'Duplicate --only IDs.');
if (options.checkOnly) process.exit(0);

const build = path.join(root, '.build');
const exportDir = path.join(build, 'solutions');
fs.mkdirSync(exportDir, { recursive: true });
function main(ids) {
  return `int main() {\n  int failed = 0;\n${ids.map(id => `  try { test_${id}(); cout << "PASS ${id}\\n"; } catch (const exception& e) { ++failed; cerr << "FAIL ${id}: " << e.what() << '\\n'; }`).join('\n')}\n  cout << "Result: " << (${ids.length} - failed) << "/${ids.length} questions passed; " << checks << " checks.\\n";\n  return failed ? 1 : 0;\n}\n`;
}
const chunks = [];
for (const id of selected) {
  const code = `namespace p${id} {\n${solutions.get(id)}\n}\n${cases.get(id)}\n`;
  chunks.push(code);
  fs.writeFileSync(path.join(exportDir, `${String(id).padStart(4, '0')}.cpp`),
    `// Generated from the Hot 100 explanation; edit the Markdown source instead.\n#include "../../tests/support.hpp"\n${code}\n${main([id])}`, 'utf8');
}
const source = path.join(build, 'hot100_tests.cpp');
fs.writeFileSync(source, `#include "../tests/support.hpp"\n${chunks.join('\n')}\n${main(selected)}`, 'utf8');
const binary = path.join(build, process.platform === 'win32' ? 'hot100_tests.exe' : 'hot100_tests');
const flags = ['-std=c++17', '-O1', '-g', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-D_GLIBCXX_ASSERTIONS'];
if (options.sanitize) flags.push('-fsanitize=address,undefined', '-fno-omit-frame-pointer');
console.log(`Compiling ${selected.length} documented solutions with ${options.compiler}...`);
// Keep paths passed to MinGW ASCII-relative: some ld builds misdecode Chinese
// absolute paths even though Node and the compiler can open the source file.
const compiled = spawnSync(options.compiler, [...flags, path.relative(root, source), '-o', path.relative(root, binary)], {
  cwd: root, encoding: 'utf8', timeout: 180000, maxBuffer: 16 * 1024 * 1024,
});
if (compiled.stdout) process.stdout.write(compiled.stdout);
if (compiled.stderr) process.stderr.write(compiled.stderr);
requireThat(!compiled.error && compiled.status === 0, `Compilation failed: ${compiled.error?.message || compiled.status}`);
const tested = spawnSync(binary, [], { cwd: root, encoding: 'utf8', timeout: 60000, maxBuffer: 16 * 1024 * 1024 });
if (tested.stdout) process.stdout.write(tested.stdout);
if (tested.stderr) process.stderr.write(tested.stderr);
requireThat(!tested.error && tested.status === 0, `Tests failed: ${tested.error?.message || tested.status}`);
console.log(`Standalone examples: ${exportDir}`);
