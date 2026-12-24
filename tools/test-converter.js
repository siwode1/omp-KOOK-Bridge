// Temporary harness: loads the real <script> block out of card2pawn.html,
// mocks the DOM, runs the conversion on the user's voting-card JSON.
const fs = require('fs');

const html = fs.readFileSync(__dirname + '/card2pawn.html', 'utf8');
const scriptMatch = html.match(/<script>([\s\S]*?)<\/script>/);
if (!scriptMatch) { console.error('no script block found'); process.exit(1); }

// ---- DOM mock ----
function makeEl() {
	return { value: '', style: {}, textContent: '', innerHTML: '', select() {}, setSelectionRange() {} };
}
const elements = {};
const document = {
	getElementById(id) { return elements[id] || (elements[id] = makeEl()); }
};

// eslint-disable-next-line no-eval
eval(scriptMatch[1]);

// ---- user's voting card (exact copy from their message) ----
const votingCard = JSON.stringify([
	{
		"type": "card",
		"size": "lg",
		"theme": "warning",
		"modules": [
			{ "type": "header", "text": { "type": "plain-text", "content": "朋友们，今晚开黑玩什么游戏？" } },
			{ "type": "divider" },
			{
				"type": "section", "mode": "right",
				"accessory": {
					"type": "button", "theme": "primary", "value": "123",
					"text": { "type": "plain-text", "content": "+1" }
				},
				"text": { "type": "kmarkdown", "content": "**英雄联盟** \n艾欧尼亚，昂扬不灭。" }
			},
			{
				"type": "context",
				"elements": [
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-09/ov2wQ8r2qZ0dc07i.gif/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-11/LjtEMkmH3U0hs0hs.jpg/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2021-01/YaJKS70ClV04g04g.png/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "kmarkdown", "content": "等12人把票投给了英雄联盟" }
				]
			},
			{
				"type": "section", "mode": "right",
				"accessory": {
					"type": "button", "theme": "primary", "value": "123",
					"text": { "type": "plain-text", "content": "+1" }
				},
				"text": { "type": "kmarkdown", "content": "**Warframe** \n<<网络连接无响应>>。" }
			},
			{
				"type": "context",
				"elements": [
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-11/reWIJpyTQt05k05k.png/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/assets/2021-01/qcU601U2IH0xc0pn.png/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-12/MKUoDHdTVK0u00u0.jpg/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "kmarkdown", "content": "等12人把票投给了Warframe" }
				]
			},
			{
				"type": "section", "mode": "right",
				"accessory": {
					"type": "button", "theme": "primary", "value": "123",
					"text": { "type": "plain-text", "content": "+1" }
				},
				"text": { "type": "kmarkdown", "content": "**CSGO** \n不听不听，无甲沙鹰。" }
			},
			{
				"type": "context",
				"elements": [
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-06/q4hNJU6KhU02s02s.jpg/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-11/acXV4jRb4A08c08c.jpg/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "image", "src": "https://img.kaiheila.cn/avatars/2020-06/SbFPjoBb5202s02s.jpg/icon", "alt": "", "size": "lg", "circle": true },
					{ "type": "kmarkdown", "content": "等12人把票投给了CSGO" }
				]
			}
		]
	}
]);

elements.input = makeEl(); elements.input.value = votingCard;
elements.funcName = makeEl(); elements.funcName.value = 'BuildVoteCard';
elements.output = makeEl();
elements.error = makeEl();
elements.warnings = makeEl();

doConvert();

console.log('=== ERROR ===');
console.log(elements.error.textContent || '(none)');
console.log('=== OUTPUT ===');
console.log(elements.output.value || '(empty)');
console.log('=== WARNINGS ===');
console.log(elements.warnings.innerHTML || '(none)');
