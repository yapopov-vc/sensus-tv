// SPDX-License-Identifier: GPL-3.0-or-later
// Loads the app's QML JavaScript libraries (".pragma library", ".import") in Node, so that the
// tests and the source checker use exactly the code that runs on the head unit.
'use strict';

const fs = require('fs');
const path = require('path');
const vm = require('vm');

const JS_DIR = path.join(__dirname, '..', 'app', 'qml', 'js');
const cache = new Map();

function load(name) {
  const file = path.resolve(JS_DIR, name);
  if (cache.has(file)) return cache.get(file);
  const source = fs.readFileSync(file, 'utf8');
  const context = vm.createContext({ console });
  const body = source.split('\n').map((line) => {
    const imp = /^\.import\s+"([^"]+)"\s+as\s+(\w+)\s*$/.exec(line);
    if (imp) {
      context[imp[2]] = load(path.join(path.dirname(path.relative(JS_DIR, file)), imp[1]));
      return '';
    }
    return /^\.pragma\s+library\s*$/.test(line) ? '' : line;
  }).join('\n');
  vm.runInContext(body, context, { filename: file });
  cache.set(file, context);
  return context;
}

module.exports = { load };
