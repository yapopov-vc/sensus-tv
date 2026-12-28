// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';

const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { check, files } = require('../../tools/check-qt51');

test('the app QML and JS use only Qt 5.1 / ES5', () => {
  const problems = files(path.join(__dirname, '..', '..', 'app', 'qml')).flatMap(check);
  assert.deepStrictEqual(problems, []);
});

test('the Qt 5.1 check catches newer syntax', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'qt51-'));
  const file = path.join(dir, 'Bad.qml');
  fs.writeFileSync(file, [
    'import QtQuick 2.5',
    'import QtQuick.Controls 1.0',
    'Item {',
    '    property var f: (x) => x',
    '    Text { topPadding: 4; text: `a` }',
    '    ListView { leftMargin: 4; anchors.leftMargin: 4 }',
    '    Component.onCompleted: { let a = "x".startsWith("y"); }',
    '}',
  ].join('\n'));
  const found = check(file).join('\n');
  for (const what of ['QtQuick newer', 'Controls', 'arrow', 'padding', 'template', 'Flickable margins', 'let', 'string/array method'])
    assert.ok(found.includes(what), what);
  assert.strictEqual(check(file).filter((p) => p.includes('Flickable margins')).length, 1);
});
