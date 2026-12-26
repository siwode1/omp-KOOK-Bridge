// Edge-case harness for card2pawn conversion branches.
const fs = require('fs');
const html = fs.readFileSync(__dirname + '/card2pawn.html', 'utf8');
const src = html.match(/<script>([\s\S]*?)<\/script>/)[1];

function makeEl() { return { value: '', style: {}, textContent: '', innerHTML: '', select() {}, setSelectionRange() {} }; }
const elements = {};
const document = { getElementById(id) { return elements[id] || (elements[id] = makeEl()); } };
eval(src);

elements.input = makeEl();
elements.funcName = makeEl(); elements.funcName.value = 'T';
elements.output = makeEl(); elements.error = makeEl(); elements.warnings = makeEl();

function run(name, json) {
	elements.input.value = typeof json === 'string' ? json : JSON.stringify(json);
	elements.output.value = ''; elements.error.textContent = ''; elements.warnings.innerHTML = '';
	doConvert();
	console.log('--- ' + name + ' ---');
	if (elements.error.textContent) console.log('ERROR: ' + elements.error.textContent.split('\n')[0]);
	const out = elements.output.value.split('\r\n').filter(l => l.indexOf('KBR_') !== -1 && l.indexOf('//') !== 0).join('\n');
	console.log(out || '(no calls)');
	const w = elements.warnings.innerHTML.match(/<li>([\s\S]*?)<\/li>/g);
	if (w) w.forEach(x => console.log('WARN: ' + x.replace(/<\/?li>/g, '').substring(0, 95)));
	console.log('');
}

run('paragraph fields', [{ type: 'card', modules: [{ type: 'section', text: { type: 'paragraph', cols: 3, fields: [{ type: 'kmarkdown', content: '**online**' }, { type: 'plain-text', content: '42' }] } }] }]);

run('action-group 5 buttons', [{ type: 'card', modules: [{ type: 'action-group', elements: [1, 2, 3, 4, 5].map(i => ({ type: 'button', theme: 'primary', click: 'return-val', value: 'v' + i, text: { type: 'plain-text', content: 'b' + i } })) }] }]);

run('countdown+invite', [{ type: 'card', modules: [{ type: 'countdown', endTime: 1700000000000, mode: 'hour' }, { type: 'invite', code: 'abc' }] }]);

run('file/audio/video skipped', [{ type: 'card', modules: [{ type: 'file', src: 'x' }, { type: 'audio' }, { type: 'video' }] }]);

run('invisible+accessory', [{ type: 'card', theme: 'invisible', modules: [{ type: 'section', text: { type: 'plain-text', content: 't' }, accessory: { type: 'button', click: 'return-val', value: 'v', text: { type: 'plain-text', content: 'b' } } }] }]);

run('link button', [{ type: 'card', modules: [{ type: 'section', text: { type: 'kmarkdown', content: 't' }, accessory: { type: 'button', click: 'link', value: 'https://x.com', text: { type: 'plain-text', content: 'go' } } }] }]);

run('image accessory left', [{ type: 'card', modules: [{ type: 'section', mode: 'left', text: { type: 'plain-text', content: 't' }, accessory: { type: 'image', src: 'u', circle: true } }] }]);

run('escape test', [{ type: 'card', modules: [{ type: 'header', text: { type: 'plain-text', content: 'q"q\\back\nnewline\ttab' } }] }]);

run('bad json', '{broken');
run('multi cards', [{ type: 'card', modules: [{ type: 'divider' }] }, { type: 'card', modules: [] }]);
run('empty modules', [{ type: 'card', modules: [] }]);
run('kmd button text warning', [{ type: 'card', modules: [{ type: 'action-group', elements: [{ type: 'button', theme: 'info', click: 'return-val', value: 'v', text: { type: 'kmarkdown', content: '**b**' } }] }] }]);
