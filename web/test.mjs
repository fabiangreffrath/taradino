#!/usr/bin/env node
// Tests of the web version, needs Node 22+ and a Chromium based browser (thorium-browser, or $BROWSER).
// Part of Taradino's web version, based on that of Chocolate Duke3D.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// usage: web/test.mjs [scenario...]		(all scenarios by default, they run at the same time)
//
// Screenshots go to build-web/test. Any console error, exception or crash is a failure.

import { spawn } from 'node:child_process';
import { createServer } from 'node:http';
import { createReadStream, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, extname, join, normalize } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
const DIST = process.env.DIST || join(ROOT, 'build-web/dist');
const OUT = join(ROOT, 'build-web/test');
const PROFILES = join(ROOT, 'build-web/profiles');
const BROWSER = process.env.BROWSER || 'thorium-browser';
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.png': 'image/png',
	'.txt': 'text/plain', '.md': 'text/plain' };

// See Web_Get() in rott/web.c
const GET = ['layout', 'entry', 'clock', 'x', 'y', 'angle', 'horizon', 'weapon', 'health', 'level', 'lives', 'score', 'mapscale',
	'missile', 'ammo', 'menu', 'gaps'];

export const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

export function serve({ failData = 0 } = {}) {
	const state = { requests: [], failData };
	const server = createServer((request, response) => {
		const path = normalize(decodeURIComponent(new URL(request.url, 'http://x').pathname));
		const file = join(DIST, path === '/' ? 'index.html' : path);
		state.requests.push(path);
		if (path === '/data.gz' && state.failData-- > 0) {
			response.writeHead(503).end();
			return;
		}
		if (!file.startsWith(DIST) || !existsSync(file)) {
			response.writeHead(404).end();
			return;
		}
		response.writeHead(200, { 'Content-Type': TYPES[extname(file)] || 'application/octet-stream',
			'Content-Length': statSync(file).size });
		createReadStream(file).pipe(response);
	});
	return new Promise((resolve) => server.listen(0, '127.0.0.1', () =>
		resolve({ ...state, state, url: `http://127.0.0.1:${server.address().port}/`, close: () => server.close() })));
}

export class Page {
	static all = new Set();
	static async open(name, url, { mobile = null, init = '', flags = [] } = {}) {
		const page = new Page();
		page.name = name;
		page.server = url;
		Page.all.add(page);
		page.errors = [];
		page.log = [];
		page.handlers = new Map();
		mkdirSync(PROFILES, { recursive: true });		// not in /tmp, which can be too small for the browser's cache
		page.profile = mkdtempSync(join(PROFILES, 'profile-'));
		page.process = spawn(BROWSER, ['--headless=new', '--ignore-gpu-blocklist', '--enable-gpu',
			'--mute-audio', '--no-first-run', '--autoplay-policy=no-user-gesture-required',
			'--remote-debugging-port=0', `--user-data-dir=${page.profile}`,
			`--window-size=1280,820`, ...flags, 'about:blank'], { stdio: 'ignore' });
		page.exited = new Promise((resolve) => page.process.once('exit', resolve));

		const portFile = join(page.profile, 'DevToolsActivePort');
		for (let i = 0; !existsSync(portFile) || !readFileSync(portFile, 'utf8').includes('\n'); i++) {
			if (i > 150)
				throw new Error("the browser didn't start");
			await sleep(100);
		}
		const port = readFileSync(portFile, 'utf8').split('\n')[0];
		const targets = await (await fetch(`http://127.0.0.1:${port}/json`)).json();
		page.socket = new WebSocket(targets.find((target) => target.type === 'page').webSocketDebuggerUrl);
		await new Promise((resolve, reject) => {
			page.socket.onopen = resolve;
			page.socket.onerror = reject;
		});
		page.pending = new Map();
		page.id = 0;
		page.socket.onmessage = ({ data }) => page.onMessage(JSON.parse(data));

		await Promise.all(['Page', 'Runtime', 'Log', 'Network'].map((domain) => page.send(`${domain}.enable`)));
		if (mobile) {
			await page.send('Emulation.setDeviceMetricsOverride', { ...mobile, deviceScaleFactor: 2, mobile: true,
				screenWidth: mobile.width, screenHeight: mobile.height });
			await page.send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
		} else {
			await page.send('Emulation.setDeviceMetricsOverride', { width: 1280, height: 720, deviceScaleFactor: 1, mobile: false });
		}
		if (init)
			await page.send('Page.addScriptToEvaluateOnNewDocument', { source: init });
		await page.goto(url);
		return page;
	}

	onMessage(message) {
		if (message.id) {
			const { resolve, reject } = this.pending.get(message.id);
			this.pending.delete(message.id);
			message.error ? reject(new Error(message.error.message)) : resolve(message.result);
			return;
		}
		const { method, params } = message;
		if (method === 'Runtime.consoleAPICalled') {
			const text = params.args.map((arg) => arg.value ?? arg.description ?? '').join(' ');
			this.log.push(text);
			if (params.type === 'error' || /glError|not supported:|INVALID_|GL error|InfoLog[^]*(error|warning)/i.test(text))
				this.errors.push(text);
		} else if (method === 'Runtime.exceptionThrown') {
			const details = params.exceptionDetails;
			this.errors.push(details.exception?.description || details.text);
		} else if (method === 'Log.entryAdded' && (params.entry.level === 'error' || /WebGL|GL_/.test(params.entry.text))) {
			this.errors.push(`${params.entry.text} ${params.entry.url || ''}`);
		}
		this.handlers.get(method)?.(params);
	}

	send(method, params = {}) {
		return new Promise((resolve, reject) => {
			this.pending.set(++this.id, { resolve, reject });
			this.socket.send(JSON.stringify({ id: this.id, method, params }));
		});
	}

	async eval(expression) {
		const { result, exceptionDetails } = await this.send('Runtime.evaluate',
			{ expression, awaitPromise: true, returnByValue: true, userGesture: true });
		if (exceptionDetails)
			throw new Error(exceptionDetails.exception?.description || exceptionDetails.text);
		return result.value;
	}

	async goto(url) {
		const loaded = new Promise((resolve) => this.handlers.set('Page.loadEventFired', resolve));
		await this.send('Page.navigate', { url });
		await loaded;
	}

	async until(what, expression, seconds = 60) {
		for (const end = Date.now() + seconds * 1000; Date.now() < end; await sleep(100))
			if (await this.eval(expression))
				return;
		await this.screenshot('timeout');
		if (process.env.VERBOSE)
			console.log(this.log.slice(-15).join('\n'));
		throw new Error(`timeout: ${what}`);
	}

	async untilLog(pattern, seconds = 60) {
		for (const end = Date.now() + seconds * 1000; Date.now() < end; await sleep(100))
			if (this.log.some((line) => pattern.test(line)))
				return;
		await this.screenshot('timeout');
		throw new Error(`timeout: ${pattern}`);
	}

	async screenshot(name) {
		const { data } = await this.send('Page.captureScreenshot', { format: 'png' });
		mkdirSync(OUT, { recursive: true });
		const file = join(OUT, `${this.name}-${name}.png`);
		writeFileSync(file, Buffer.from(data, 'base64'));
		return file;
	}

	// Position in the page of a point in the game's 640x480 coordinates.
	async point(x, y) {
		const rect = await this.eval(`(() => { const r = document.getElementById('canvas').getBoundingClientRect();
			return [r.x, r.y, r.width, r.height]; })()`);
		return { x: rect[0] + x / 640 * rect[2], y: rect[1] + y / 480 * rect[3] };
	}

	async click(x, y) {
		const at = await this.point(x, y);
		await this.send('Input.dispatchMouseEvent', { type: 'mouseMoved', ...at });
		await sleep(120);
		await this.send('Input.dispatchMouseEvent', { type: 'mousePressed', button: 'left', clickCount: 1, ...at });
		await sleep(80);
		await this.send('Input.dispatchMouseEvent', { type: 'mouseReleased', button: 'left', clickCount: 1, ...at });
		await sleep(120);
	}

	touch(type, ...touchPoints) {
		return this.send('Input.dispatchTouchEvent', { type, touchPoints });
	}

	async tapAt(at) {
		await this.touch('touchStart', at);
		await sleep(60);
		await this.touch('touchEnd');
		await sleep(150);
	}

	async tap(x, y) {
		await this.tapAt(await this.point(x, y));
	}

	center(id) {
		return this.eval(`(() => { const r = document.getElementById('${id}').getBoundingClientRect();
			return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`);
	}

	async key(key, code, vk, ms = 80) {
		const params = { key, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk };
		await this.send('Input.dispatchKeyEvent', { type: 'rawKeyDown', ...params });
		await sleep(ms);
		await this.send('Input.dispatchKeyEvent', { type: 'keyUp', ...params });
		await sleep(80);
	}

	async play() {
		await this.eval(`document.body.classList.contains('start') || document.body.classList.contains('message') ? document.getElementById('play').click() : 0`);
		await this.until('game start', `document.body.className.includes('start') === false && !document.body.classList.contains('loading') || document.body.classList.contains('message')`);
		if (await this.eval(`document.body.classList.contains('message')`))
			throw new Error(await this.eval(`document.getElementById('text').textContent`));
	}

	async type(text) {
		for (const key of text) {
			const params = { key, code: `Key${key.toUpperCase()}`, windowsVirtualKeyCode: key.toUpperCase().charCodeAt(0) };
			await this.send('Input.dispatchKeyEvent', { type: 'keyDown', text: key, ...params });
			await sleep(50);
			await this.send('Input.dispatchKeyEvent', { type: 'keyUp', ...params });
			await sleep(50);
		}
	}

	get(what) {
		return this.eval(`Module._Web_Get(${GET.indexOf(what)})`);
	}

	// From the start button to the main menu, skipping the intro.
	async toMenu(skip = () => this.key('Escape', 'Escape', 27)) {
		await this.play();
		for (let i = 0; i < 20 && await this.get('layout') !== MENU; i++) {
			await skip();
			// Another key would close the menu again
			await this.until('', `Module._Web_Get(0) === ${MENU}`, 2).catch(() => {});
		}
		await this.until('menu', `Module._Web_Get(0) === ${MENU}`, 5);
		await sleep(800);
	}

	async close() {
		Page.all.delete(this);
		await this.send('Browser.close').catch(() => {});
		await Promise.race([this.exited, sleep(5000)]);
		this.process.kill();
		rmSync(this.profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
	}
}


// ---------------------------------------------------------------- Scenarios

// Layouts, see rott/web.c
const GAME = 1, MENU = 2, MAP = 3;
// Entries of the main menu
const LOAD = 2, SAVE = 3, OPTIONS = 4, ORDER = 5, SCORES = 6, BACK = 7, QUIT = 8;

function check(what, condition) {
	if (!condition)
		throw new Error(`failed: ${what}`);
}

const PHONE = { width: 844, height: 390 };
const PHONE_PORTRAIT = { width: 390, height: 844 };

const enter = (page) => page.key('Enter', 'Enter', 13);
const escape = (page) => page.key('Escape', 'Escape', 27);
const has = (page, name) => page.eval(`document.body.classList.contains('${name}')`);
const until = (page, name, seconds = 30) => page.until(`layout ${name}`, `Module._Web_Get(0) === ${name}`, seconds);

// A level is running
async function inGame(page) {
	await until(page, GAME);
	await page.until('moving clock', `(() => { const t = Module._Web_Get(2); return new Promise((resolve) =>
		setTimeout(() => resolve(Module._Web_Get(2) > t), 100)); })()`);
	await sleep(600);
}

async function select(page, number) {
	for (let i = 0, entry; i < 30 && (entry = await page.get('entry')) !== number; i++) {
		await page.key('ArrowDown', 'ArrowDown', 40);
		// A busy computer needs longer. Pressing again too early would skip an entry.
		for (let wait = 0; wait < 30 && await page.get('entry') === entry; wait++)
			await sleep(100);
		await sleep(350);
	}
	check(`entry ${number}`, await page.get('entry') === number);
}

// From the main menu. The menus for the player and the difficulty come first.
async function newGame(page, press = enter) {
	for (let i = 0; i < 12 && await page.get('layout') !== GAME; i++) {
		await press(page);
		await sleep(900);
	}
	await inGame(page);
}

const where = async (page) => [await page.get('x'), await page.get('y'), await page.get('angle')];
const distance = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]) / 65536;		// in tiles
// How far, in the game's units: 2048 are a full circle
const turned = (from, to) => Math.abs(((to - from + 3072) & 2047) - 1024);
// A direction in which the player can walk isn't known, so some are tried.
async function walk(page) {
	for (let i = 0; i < 8; i++) {
		const start = await where(page);
		await page.key('ArrowUp', 'ArrowUp', 38, 700);
		if (distance(start, await where(page)) > 1)
			return;
		await page.key('ArrowRight', 'ArrowRight', 39, 400);
	}
	throw new Error('failed: walking');
}

// Escape would ask if the player wants to quit
async function back(page) {
	await sleep(600);
	await select(page, BACK);
	await enter(page);
	await inGame(page);
}

async function save(page, name, slot) {
	await escape(page);
	await until(page, MENU);
	await sleep(600);
	await select(page, SAVE);
	await enter(page);
	await sleep(800);
	await select(page, slot);
	await enter(page);
	await sleep(500);
	await page.type(name);
	await page.screenshot(`save${slot}`);
	await enter(page);
	await sleep(1000);
	if (await page.get('layout') === MENU)
		await back(page);
	await inGame(page);
}

async function load(page, slot) {
	await select(page, LOAD);
	await enter(page);
	await sleep(800);
	await select(page, slot);
	await page.screenshot('load');
	await enter(page);
	await inGame(page);
}

async function quit(page) {
	await select(page, QUIT);
	await enter(page);
	await sleep(600);
	await page.screenshot('quit');
	await enter(page);
	await sleep(3000);
	await page.screenshot('endscreen');
	await enter(page);
	await page.until('end', `document.body.classList.contains('message')`, 10);
	check('end screen text', (await page.eval(`document.getElementById('text').textContent`)).startsWith('Thanks for playing!'));
	await page.screenshot('end');
}

const SCENARIOS = {
	// The start screen, then quit.
	async start(server) {
		const page = await Page.open('start', server.url);
		const text = await page.eval(`document.getElementById('start').innerText`);
		for (const part of ['Click here to load', 'MB download', 'Escape', 'Apogee', 'GPL-2.0-or-later', 'GPL-3.0-or-later'])
			check(`start screen says "${part}"`, text.includes(part));
		for (const link of await page.eval(`[...document.querySelectorAll('#start a')].map((a) => a.getAttribute('href')).filter((a) => !a.startsWith('http'))`))
			check(`link ${link}`, (await fetch(server.url + link)).ok);
		await page.screenshot('start');
		await page.toMenu();
		await page.screenshot('menu');
		for (const number of [ORDER, SCORES]) {
			await select(page, number);
			await enter(page);
			await sleep(1000);
			await page.screenshot(`page${number}`);
			for (let i = 0; i < 9 && !(await page.get('layout') === MENU && await page.get('menu') === 0); i++) {
				await escape(page);
				await sleep(700);
			}
			await sleep(700);
		}
		await quit(page);
		return page;
	},

	// The titles without any input. The shareware version has no demos, so they start again after the high scores.
	async titles(server) {
		const page = await Page.open('titles', server.url);
		await page.play();
		for (let i = 0; i < 7; i++) {
			await sleep(7000);
			await page.screenshot(`${i}`);
		}
		await page.toMenu();
		return page;
	},

	menus1: (server) => monkey(server, 'menus1', 1),
	menus2: (server) => monkey(server, 'menus2', 2),
	menus3: (server) => monkey(server, 'menus3', 3),

	// Keyboard and mouse
	async game(server) {
		const page = await Page.open('game', server.url);
		await page.toMenu();
		await newGame(page);
		await page.screenshot('start');
		await walk(page);
		await page.key('Control', 'ControlLeft', 17, 500);
		await page.key(' ', 'Space', 32);
		await page.screenshot('walked');

		await page.key('Tab', 'Tab', 9);
		await until(page, MAP, 5);
		const scale = await page.get('mapscale');
		await page.key('PageUp', 'PageUp', 33);
		await sleep(300);
		check('the map zooms', await page.get('mapscale') > scale);
		await page.screenshot('map');
		await page.key('Tab', 'Tab', 9);
		await inGame(page);

		await escape(page);
		await until(page, MENU);
		await page.screenshot('menu');
		await back(page);

		let angle = await page.get('angle');
		await page.click(320, 200);				// gives the mouse to the game
		await page.until('locked mouse', `document.pointerLockElement === document.getElementById('canvas')`, 5);
		await sleep(300);
		for (let i = 0; i < 10; i++)
			await page.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: 640 + i * 10, y: 300 });
		await sleep(300);
		check('the mouse turns', turned(angle, await page.get('angle')) > 10);
		await page.click(320, 200);
		await page.eval(`document.exitPointerLock()`);	// what the browser does for Escape
		await until(page, MENU);
		await back(page);

		// A hidden page pauses the game
		await page.eval(`Object.defineProperty(document, 'hidden', { get: () => window.isHidden });
			window.isHidden = true; document.dispatchEvent(new Event('visibilitychange'));
			window.isHidden = false; document.dispatchEvent(new Event('visibilitychange'))`);
		await until(page, MENU);
		return page;
	},

	// Saved games and settings survive a reload.
	async saves(server) {
		const page = await Page.open('saves', server.url);
		await page.toMenu();
		await newGame(page);
		await walk(page);
		const place = await where(page);
		await save(page, 'first', 0);
		check('stored', await page.eval(`localStorage.getItem('taradino.file.rottgam0.rot')?.length > 10000`));
		await walk(page);
		await save(page, 'second', 1);
		await walk(page);

		await page.goto(server.url);
		await page.toMenu();
		check('data comes from the cache', server.requests.filter((path) => path.endsWith('.gz')).length === 1);
		await load(page, 0);
		const now = await where(page);
		check(`loaded in the same place: ${now}, was ${place}`, distance(now, place) < 0.5 && turned(now[2], place[2]) < 20);
		await page.screenshot('loaded');

		// Delete the second one
		await escape(page);
		await until(page, MENU);
		await sleep(600);
		await select(page, LOAD);
		await enter(page);
		await sleep(800);
		await select(page, 1);
		await page.key('Delete', 'Delete', 46);
		await sleep(600);
		await page.screenshot('delete');
		await enter(page);
		await sleep(600);
		check('deleted', await page.eval(`localStorage.getItem('taradino.file.rottgam1.rot')`) === null);
		check('the other one is still there', await page.eval(`localStorage.getItem('taradino.file.rottgam0.rot') !== null`));

		// A damaged one is left out
		await page.eval(`localStorage.setItem('taradino.file.rottgam0.rot', '100:abc')`);
		await page.goto(server.url);
		await page.toMenu();
		check('no error for the damaged game', !page.errors.length);
		return page;
	},

	// No storage at all, and a download that fails twice.
	async trouble(server) {
		server.state.failData = 2;
		const page = await Page.open('trouble', server.url, { init: `
			Object.defineProperty(window, 'localStorage', { get() { throw new Error('blocked'); } });` });
		for (let i = 0; i < 2; i++) {
			await page.eval(`document.getElementById('${i ? 'retry' : 'play'}').click()`);
			await sleep(200);
			await page.until('message', `document.body.classList.contains('message')`, 10);
		}
		await page.screenshot('download');
		page.errors = [];						// the browser has reported the failed downloads
		await page.eval(`document.getElementById('retry').click()`);
		await page.until('game', `!document.body.classList.contains('loading') && !document.body.classList.contains('message')`, 20);
		await page.toMenu();
		await newGame(page);
		await save(page, 'lost', 0);
		check('there is a notice', await page.eval(`!document.getElementById('notice').hidden || document.getElementById('notice').textContent !== ''`));
		return page;
	},

	// A browser without JSPI
	async old(server) {
		const page = await Page.open('old', server.url, { init: `delete WebAssembly.Suspending;` });
		await page.eval(`document.getElementById('play').click()`);
		await page.until('message', `document.body.classList.contains('message')`, 5);
		check('the message names JSPI', (await page.eval(`document.getElementById('text').textContent`)).includes('JSPI'));
		await page.screenshot('message');
		return page;
	},

	// Space for the first saved game only
	async full(server) {
		const page = await Page.open('full', server.url);
		await page.toMenu();
		await newGame(page);
		await save(page, 'old', 0);
		const old = await page.eval(`localStorage.getItem('taradino.file.rottgam0.rot')`);
		await page.eval(`for (let size = 1 << 20; size; size >>= 1)
			try { for (let i = 0; i < 9; i++) localStorage.setItem('other' + size + '-' + i, 'x'.repeat(size)); } catch {}`);
		await save(page, 'new', 1);
		check('there is a notice', await page.eval(`document.getElementById('notice').textContent !== ''`));
		await page.screenshot('notice');
		check('the other saved game is kept', await page.eval(`localStorage.getItem('taradino.file.rottgam0.rot')`) === old);
		return page;
	},

	// Dying, the statistics after a level, and the next level
	async ending(server) {
		const page = await Page.open('ending', server.url);
		await page.toMenu();
		await newGame(page);
		const lives = await page.get('lives');
		await page.eval('Module._Web_Test(0)');
		await sleep(1500);
		await page.screenshot('dead');
		for (let i = 0; i < 15 && await page.get('lives') === lives; i++) {
			await page.key(' ', 'Space', 32);
			await sleep(700);
		}
		check('a life less', await page.get('lives') === lives - 1);
		await inGame(page);
		await page.screenshot('again');

		await page.eval('Module._Web_Test(1)');
		await sleep(5000);
		await page.screenshot('statistics');
		for (let i = 0; i < 20 && !(await page.get('layout') === GAME && await page.get('level') === 1); i++) {
			await enter(page);
			await sleep(1000);
		}
		await inGame(page);
		check('the next level', await page.get('level') === 1);
		await page.screenshot('next');
		return page;
	},

	phone: (server) => phone(server, 'phone', PHONE),
	portrait: (server) => phone(server, 'portrait', PHONE_PORTRAIT),
};

// Random keys in the menus: finds functions that are called with the wrong type, which ends the game in WebAssembly.
async function monkey(server, name, seed) {
	const page = await Page.open(name, server.url);
	await page.toMenu();
	const keys = [['ArrowDown', 40], ['ArrowDown', 40], ['ArrowUp', 38], ['ArrowLeft', 37], ['ArrowRight', 39], ['Enter', 13],
		['Enter', 13], ['Enter', 13], ['Escape', 27], [' ', 32]];
	let state = seed * 7919, n = 0;
	for (const end = Date.now() + 50000; Date.now() < end; n++) {
		if (await has(page, 'message')) {
			check('the game has been quit', (await page.eval(`document.getElementById('text').textContent`)).startsWith('Thanks'));
			await page.goto(server.url);
			await page.toMenu();
		}
		state = (Math.imul(state, 1103515245) + 12345) >>> 0;
		const [key, code] = keys[(state >>> 16) % keys.length];
		await page.key(key, key === ' ' ? 'Space' : key, code);
		await sleep(150);
		if (n % 40 === 0)
			await page.screenshot(`${n / 40}`);
	}
	return page;
}

async function phone(server, name, mobile) {
	const page = await Page.open(name, server.url, { mobile });
	const press = async (id, ms = 60) => {
		await page.touch('touchStart', await page.center(id));
		await sleep(ms);
		await page.touch('touchEnd');
		await sleep(400);
	};
	const held = () => page.eval(`[...document.querySelectorAll('.held')].map((key) => key.id).sort().join()`);
	// A point on the D-pad, from -1 to 1
	const pad = (x, y) => page.eval(`(() => { const r = document.getElementById('pad').getBoundingClientRect();
		return { x: r.x + r.width * (0.5 + 0.5 * ${x}), y: r.y + r.height * (0.5 + 0.5 * ${y}) }; })()`);
	const drag = async (x, y, from = { x: 320, y: 150 }) => {
		const start = from.x === undefined ? await page.center(from) : await page.point(from.x, from.y);
		await page.touch('touchStart', start);
		for (let i = 1; i <= 10; i++) {
			await page.touch('touchMove', { x: start.x + x * i / 10, y: start.y + y * i / 10 });
			await sleep(30);
		}
		await page.touch('touchEnd');
		await sleep(300);
	};

	await page.screenshot('start');
	check('touch help', (await page.eval(`document.getElementById('start').innerText`)).includes('pad on the left'));
	await page.tapAt(await page.center('play'));
	await page.play();
	for (let i = 0; i < 30 && await page.get('layout') !== MENU; i++) {
		await page.tap(320, 240);				// "press any key"
		await sleep(400);
	}
	await sleep(1000);
	await page.screenshot('menu');
	await press('down');
	await page.until('next entry', `Module._Web_Get(1) === 1`, 2);
	await press('up');
	await page.until('first entry', `Module._Web_Get(1) === 0`, 2);
	await press('fire');
	await sleep(600);
	await page.screenshot('player');
	await press('back');
	await sleep(600);
	await newGame(page, () => press('fire'));
	check('touch keys are shown', await page.eval(`getComputedStyle(document.getElementById('use')).display !== 'none'`));
	await page.screenshot('game');
	await page.eval('Module._Web_Test(3)');		// guards would shoot the player while we test

	// Walking. Towards the edge is running
	let start = await where(page);
	const finger = { ...await pad(0, -0.6), id: 1 }, trigger = { ...await page.center('fire'), id: 2 };
	await page.touch('touchStart', finger);
	await sleep(100);
	check('up is held', await held() === 'up');
	check('not running', !await page.eval(`document.getElementById('pad').classList.contains('run')`));
	await sleep(400);
	const walked = distance(start, await where(page));
	check(`walking: ${walked}`, walked > 0.5);
	check('without turning', turned(start[2], await page.get('angle')) < 5);
	Object.assign(finger, await pad(0, -0.9));
	await page.touch('touchMove', finger);
	await sleep(100);
	check('running', await page.eval(`document.getElementById('pad').classList.contains('run')`));
	Object.assign(finger, await pad(0.5, -0.5));
	await page.touch('touchMove', finger);
	await sleep(50);
	check('diagonal', await held() === 'right,up');
	await page.touch('touchStart', finger, trigger);
	await sleep(400);
	check('two fingers', await held() === 'fire,right,up');
	await page.screenshot('held');
	check('turning', turned(start[2], await page.get('angle')) > 50);
	await page.touch('touchEnd');
	await sleep(200);
	check('all is released', await held() === '');

	// Dragging on the picture, and from FIRE
	let angle = await page.get('angle');
	await drag(mobile.width / 8, 0);
	const side = turned(angle, await page.get('angle'));
	check(`dragging turns: ${side}`, side > 40 && side < 700);
	const horizon = await page.get('horizon');
	await drag(0, -40);
	const up = await page.get('horizon') - horizon;
	check(`dragging looks up: ${up}`, up > 15);
	await page.screenshot('up');
	await drag(0, 40);
	angle = await page.get('angle');
	await drag(-60, 0, 'fire');
	check('dragging from FIRE turns', turned(angle, await page.get('angle')) > 30);

	// Weapons
	await page.eval('Module._Web_Test(2)');
	const weapons = new Set();
	for (let i = 0; i < 4; i++) {
		await press('weapon');
		await sleep(900);
		weapons.add(await page.get('weapon'));
	}
	// The player may have picked up a heat-seeker on the way
	const owned = await page.get('missile') === -1 ? 3 : 4;
	check(`${owned} weapons: ${[...weapons]}`, weapons.size === owned);
	await press('use');

	await press('map');
	await until(page, MAP, 5);
	await sleep(300);
	const scale = await page.get('mapscale');
	await press('weapon');
	check('zoom out', await page.get('mapscale') > scale);
	await page.screenshot('map');
	await press('fire');
	check('zoom in', await page.get('mapscale') === scale);
	await press('back');
	await inGame(page);

	// Name of a saved game
	await press('menu');
	await until(page, MENU);
	await sleep(600);
	for (let i = 0; i < 12 && await page.get('entry') !== SAVE; i++)
		await press('down');
	await press('fire');
	await sleep(600);
	await press('fire');
	await page.until('text field', `document.body.classList.contains('name')`, 5);
	await page.screenshot('name');
	await page.eval(`document.getElementById('cancel').click()`);
	await sleep(500);
	check('cancelled', !await has(page, 'name'));
	await press('fire');
	await page.until('text field', `document.body.classList.contains('name')`, 5);
	await page.eval(`document.getElementById('nametext').value = 'On the phone'; document.querySelector('#name button').click()`);
	await sleep(1500);
	check('saved', await page.eval(`localStorage.getItem('taradino.file.rottgam0.rot') !== null`));
	await page.screenshot('saved');
	return page;
}

async function run(name) {
	const server = await serve();
	let page;
	const started = Date.now();
	try {
		page = await SCENARIOS[name](server);
		check(`no errors in the console, but got:\n${[...new Set(page.errors)].slice(0, 5).join('\n')}`, !page.errors.length);
		console.log(`ok      ${name} (${((Date.now() - started) / 1000).toFixed(0)} s)`);
		return true;
	} catch (error) {
		console.log(`FAILED  ${name}: ${error.message}`);
		for (const other of Page.all)
			if (other.server === server.url && other.errors.length)
				console.log([...new Set(other.errors)].slice(0, 5).join('\n'));
		return false;
	} finally {
		await Promise.all([...Page.all].filter((other) => other.server === server.url).map((other) => other.close()));
		server.close();
	}
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
	const names = process.argv.length > 2 ? process.argv.slice(2) : Object.keys(SCENARIOS);
	const results = await Promise.all(names.map(run));
	process.exit(results.every(Boolean) ? 0 : 1);
}
