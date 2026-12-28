#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-or-later
// The head unit runs Qt 5.1: QtQuick 2.0 and an ES5 JavaScript engine. The desktop preview runs a newer
// Qt and would accept newer syntax silently, so this refuses what Qt 5.1 lacks.
//
//   node tools/check-qt51.js [dir]
'use strict';

const fs = require('fs');
const path = require('path');

const ROOT = process.argv[2] || path.join(__dirname, '..', 'app', 'qml');
const RULES = [
  [/=>/, 'arrow function (ES6)'],
  [/\blet\s/, 'let (ES6)'],
  [/\bconst\s/, 'const (ES6)'],
  [/`/, 'template literal (ES6)'],
  [/\.(startsWith|endsWith|includes|padStart|padEnd|repeat)\(/, 'ES6 string/array method'],
  [/\b(Object\.assign|Array\.from|Array\.of|Promise|Symbol|Map|Set)\b(?!\s*:)/, 'ES6 built-in'],
  [/\b(top|bottom|left|right)Padding\s*:/, 'padding properties (Qt 5.6)'],
  [/(?<!anchors\.)\b(left|right|top|bottom)Margin\s*:/, 'Flickable margins (Qt 5.3) — use anchors.*Margin'],
  [/\bfontSizeMode\b/, 'Text.fontSizeMode (Qt 5.2)'],
  [/\bQt\.callLater\b/, 'Qt.callLater (Qt 5.8)'],
  [/import\s+QtQuick\.(Controls|Layouts|Dialogs)/, 'QtQuick.Controls/Layouts/Dialogs are not on the unit'],
  [/import\s+QtQuick\s+2\.[1-9]/, 'QtQuick newer than 2.0'],
  [/import\s+QtMultimedia/, 'QtMultimedia is not on the unit (preview only)'],
  [/^\s*pragma\s+Singleton/, 'QML singletons'],
];

function files(dir) {
  return fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) return e.name === 'vendor' ? [] : files(p);
    return /\.(qml|js)$/.test(e.name) ? [p] : [];
  });
}

function check(file) {
  const problems = [];
  fs.readFileSync(file, 'utf8').split('\n').forEach((line, i) => {
    const code = line.replace(/\/\/.*$/, '').replace(/"(?:[^"\\]|\\.)*"/g, '""');
    for (const [re, what] of RULES) {
      if (re.test(code)) problems.push(`${path.relative(process.cwd(), file)}:${i + 1}: ${what}`);
    }
  });
  return problems;
}

if (require.main === module) {
  const problems = files(ROOT).flatMap(check);
  problems.forEach((p) => console.error(p));
  console.error(problems.length ? `FAILED: ${problems.length} problem(s)` : 'OK: Qt 5.1 / ES5 only');
  process.exit(problems.length ? 1 : 0);
}

module.exports = { check, files };
