// The browser's side of the web version: loading, saving, sound and mouse.
// The game calls the functions in Module.page, see rott/web.c.
// Part of Taradino's web version, based on that of Chocolate Duke3D.
// SPDX-License-Identifier: GPL-3.0-or-later

'use strict';

const $ = (id) => document.getElementById(id);
const canvas = $('canvas');
const body = document.body.classList;

const STORAGE_PREFIX = 'taradino.';
// These are filled in by build.sh
const DATA_HASH = '@DATA_HASH@';
const DATA_FILES = JSON.parse('@DATA_FILES@');	// [[name, size], ...], in the order of the data
const DATA_SIZE = DATA_FILES.reduce((sum, [, size]) => sum + size, 0);
const GAME_HASH = '@GAME_HASH@';

const LOOK_SPEED = 1400;		// mouse movement of a finger that drags over the whole picture

let running = false;


// ---------------------------------------------------------------- Messages

function showLoading(text) {
	$('progress').textContent = text;
	body.add('loading');
}

function hideLoading() {
	body.remove('loading');
	canvas.focus();
}

// Shows a message with a button. The game's picture stays visible behind it.
function showMessage(text, buttonText, onClick) {
	$('text').textContent = text;
	$('retry').textContent = buttonText;
	$('retry').onclick = () => {
		body.remove('message');
		onClick();
	};
	body.add('message');
}

function crash(text) {
	if (!running && body.contains('message'))
		return;					// keep the first message, it's the one that matters
	running = false;
	Touch.setLayout(0);
	suspendAudio();
	showMessage(text, 'Reload', () => location.reload());
}


// Goes away by itself
function showNotice(text) {
	$('notice').textContent = text;
	$('notice').hidden = false;
	setTimeout(() => $('notice').hidden = true, 8000);
}


// ---------------------------------------------------------------- Download

// Kept in the Cache API under its hash, because browsers don't like to keep files this large in their own cache.
async function fetchData(url) {
	let cache = null;
	try {
		cache = await caches.open(`${STORAGE_PREFIX}data`);
		const cached = await cache.match(url);
		if (cached)
			return cached;
		for (const old of await cache.keys())
			await cache.delete(old);
	} catch (error) {			// private windows, and pages without https
		console.warn("Can't use the cache:", error);
		cache = null;
	}

	const response = await fetch(url);
	if (!response.ok)
		throw new Error(`${response.status} ${response.statusText}`);
	cache?.put(url, response.clone()).catch((error) => console.warn("Couldn't cache the data:", error));
	return response;
}

async function forgetData() {
	try {
		await caches.delete(`${STORAGE_PREFIX}data`);
	} catch {}					// (there's no cache in private windows)
}

async function downloadData() {
	const response = await fetchData(`data.gz?${DATA_HASH}`);
	const total = Number(response.headers.get('Content-Length'));
	const reader = response.body.getReader();
	let received = 0;
	const packed = new ReadableStream({
		async pull(controller) {
			const { done, value } = await reader.read();
			if (done) {
				controller.close();
				return;
			}
			received += value.length;
			showLoading(`Loading… ${total ? `${Math.min(100, Math.floor(100 * received / total))}%` : `${(received / 1e6).toFixed(0)} MB`}`);
			controller.enqueue(value);
		},
		cancel: (reason) => reader.cancel(reason),
	});

	// The web server may have it unpacked by the browser already.
	const [head, all] = packed.tee();
	const headReader = head.getReader();
	const { value: start } = await headReader.read();
	headReader.cancel();
	const isPacked = start && start[0] === 0x1f && start[1] === 0x8b;
	const unpacked = (isPacked ? all.pipeThrough(new DecompressionStream('gzip')) : all).getReader();

	const data = new Uint8Array(DATA_SIZE);
	let size = 0;
	for (;;) {
		const { done, value } = await unpacked.read();
		if (done)
			break;
		if (size + value.length > DATA_SIZE)
			throw new Error('unexpected size');
		data.set(value, size);
		size += value.length;
	}
	if (size !== DATA_SIZE)
		throw new Error('incomplete');
	return data;
}

async function downloadDataWithRetries() {
	for (;;) {
		try {
			showLoading('Loading…');
			return await downloadData();
		} catch (error) {
			console.warn(error);
			await forgetData();
			await new Promise((resolve) =>
				showMessage(`Couldn't download the game's data.\n${error.message}`, 'Retry', resolve));
		}
	}
}


// For the messages at the end
function savedText() {
	return Saves.failed() ? '' : '\nYour saved games and settings are kept in this browser.';
}


// ---------------------------------------------------------------- Audio

// The game's audio context isn't reachable from outside, so remember it when it's made.
const audioContexts = [];
for (const name of ['AudioContext', 'webkitAudioContext']) {
	const Original = window[name];
	if (Original)
		window[name] = class extends Original {
			constructor(...args) {
				super(...args);
				audioContexts.push(this);
			}
		};
}

function allAudioContexts() {
	return audioContexts.filter((context) => context.state !== 'closed');
}

function suspendAudio() {
	allAudioContexts().forEach((context) => context.suspend());
}

function resumeAudio() {
	allAudioContexts().forEach((context) => context.resume());
}


// ---------------------------------------------------------------- Mouse

// SDL could do this, too, but there the speed would depend on the game's resolution.

const isLocked = () => document.pointerLockElement === canvas;
let wasLocked = false;

async function lockMouse() {
	try {
		await canvas.requestPointerLock();
	} catch (error) {			// too soon after Escape, for example. The next click tries again.
		console.log("Couldn't lock the mouse:", error.message);
	}
}

// The click that gives the mouse to the game shall not fire a gun.
$('view').addEventListener('mousedown', (event) => {
	if (!running || isLocked() || body.contains('touch'))
		return;
	event.preventDefault();
	event.stopPropagation();
	canvas.focus();
	lockMouse();
}, true);

window.addEventListener('mousemove', (event) => {
	if (running && isLocked())
		Module._Web_Look(event.movementX, event.movementY);
});

// Browsers keep Escape for themselves while the mouse is locked. It shall open the menu anyway.
document.addEventListener('pointerlockchange', () => {
	if (running && wasLocked && !isLocked())
		Module._Web_OpenMenu();
	wasLocked = isLocked();
});

let idleTimer = 0;
function onMouseMove() {
	body.remove('idle');
	clearTimeout(idleTimer);
	idleTimer = setTimeout(() => body.add('idle'), 2500);
}
window.addEventListener('mousemove', onMouseMove);
onMouseMove();

canvas.addEventListener('webglcontextlost', (event) => {
	event.preventDefault();
	crash(`The browser has reset the graphics. Please reload the page.${savedText()}`);
});


// ---------------------------------------------------------------- Full screen

// With the touch controls. iPhones can't do it.
async function toggleFullScreen() {
	try {
		if (document.fullscreenElement)
			await document.exitFullscreen();
		else
			await document.documentElement.requestFullscreen({ navigationUI: 'hide' });
	} catch (error) {
		console.log("Couldn't change to full screen:", error.message);
	}
}

// The browser can leave it, too.
function onFullScreenChange() {
	if (running)
		Module._Web_SetFullScreen(document.fullscreenElement ? 1 : 0);
}
document.addEventListener('fullscreenchange', onFullScreenChange);


// ---------------------------------------------------------------- Text input

// Only for touch screens, see WEB_AskText().
function askText(current, maxLength) {
	body.add('name');
	$('nametext').maxLength = maxLength;
	$('nametext').value = current;
	$('nametext').focus();
}

function sendText(ok) {
	$('nametext').blur();
	body.remove('name');
	window.scrollTo(0, 0);			// the phone's keyboard may have moved the page
	const text = Module.stringToNewUTF8($('nametext').value.trim());
	Module._Web_SetText(text, ok);
	Module._free(text);
	canvas.focus();
}

$('name').addEventListener('submit', (event) => {
	event.preventDefault();
	sendText(1);
});
$('cancel').onclick = () => sendText(0);
// Keep the game from getting (and blocking) these keys.
for (const type of ['keydown', 'keyup', 'keypress'])
	$('name').addEventListener(type, (event) => event.stopPropagation());


// ---------------------------------------------------------------- Start

function onVisibilityChange() {
	if (!running)
		return;
	if (document.hidden) {
		Module._Web_OpenMenu();		// for the time after that, hidden pages don't get any frames
		suspendAudio();
	} else {
		resumeAudio();
	}
}
document.addEventListener('visibilitychange', onVisibilityChange);

// iOS suspends audio after a phone call or when Siri comes up, and wants a touch to resume it.
window.addEventListener('pointerdown', () => {
	if (running && !document.hidden)
		resumeAudio();
});

function checkBrowser() {
	if (typeof WebAssembly === 'undefined' || !('Suspending' in WebAssembly))
		return 'This browser is too old to run the game: it needs JSPI, which is part of Chrome and Edge 137, '
			+ 'Firefox 153 and Safari 27.';
	if (typeof DecompressionStream === 'undefined' || !document.createElement('canvas').getContext('webgl2'))
		return 'This browser is too old to run the game, or its graphics are switched off: it needs WebGL 2.';
	return '';
}

async function start() {
	body.remove('start');
	body.add('loading');

	const problem = checkBrowser();
	if (problem) {
		crash(problem);
		return;
	}

	let data = await downloadDataWithRetries();
	showLoading('Starting…');

	window.Module = {
		canvas,
		arguments: new URLSearchParams(location.search).getAll('arg'),
		locateFile: (file) => `${file}?${GAME_HASH}`,
		print: (text) => console.log(text),
		printErr: (text) => console.warn(text),
		onAbort: (reason) => crash(`The game has crashed.\n${reason}`),
		preRun: [() => {
			let position = 0;
			for (const [name, size] of DATA_FILES) {
				Module.FS_createDataFile('/', name, data.subarray(position, position + size), true, false, true);
				position += size;
			}
			data = null;
		}],
		page: {
			setLayout: (layout) => {
				if (!running) {
					running = true;
					hideLoading();
					Module._Web_SetTouch(body.contains('touch') ? 1 : 0);
					onFullScreenChange();
				}
				Touch.setLayout(layout);
			},
			toggleFullScreen,
			ended: (error) => {
				if (document.pointerLockElement)
					document.exitPointerLock();
				crash(error ? `The game can't go on.\n${error}` : `Thanks for playing!${savedText()}`);
			},
			askText,
			storeFiles: (files, folder) => {
				if (!Saves.store(files, folder))
					showNotice("Your browser doesn't let the game save anything, or there's no space left. What you save now will be lost when you leave.");
			},
			restoreFiles: (files, folder) => Saves.restore(files, folder),
		},
	};

	window.addEventListener('error', (event) => crash(`The game has crashed.\n${event.message}`));
	window.addEventListener('unhandledrejection', (event) => running || crash(`The game couldn't start.\n${event.reason}`));

	const script = document.createElement('script');
	script.src = `taradino.js?${GAME_HASH}`;
	script.onerror = () => crash("Couldn't download the game.");
	script.onload = () => {
		Touch.init({
			buttons: (bits) => running && Module._Web_Touch(bits),
			// The same as the mouse. Turning by half a circle needs the same part of the screen everywhere.
			look: (x, y) => {
				const scale = LOOK_SPEED / canvas.clientWidth;
				if (running)
					Module._Web_Look(x * scale, y * scale);
			},
			device: (touch) => running && Module._Web_SetTouch(touch),
		});
	};
	document.body.append(script);
}

$('play').onclick = start;
$('play').focus();
