// Touch controls. index.html has the keys and how they look.
// Part of Taradino's web version, based on that of Chocolate Duke3D.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every finger is tracked on its own, and can slide from one key to another.
// Dragging on the picture turns and looks up and down, and so does a finger that started on FIRE.
// The keys disappear as soon as a real keyboard is used, and come back with the next touch.

'use strict';

const Touch = (() => {
	// Bit numbers of the buttons: keep in sync with rott/web.c
	const BUTTONS = ['up', 'down', 'left', 'right', 'run', 'fire', 'use', 'weapon', 'map', 'menu'];
	// Keep in sync with rott/web.c
	const ANY_KEY = 0, GAME = 1, MENU = 2, MAP = 3;
	const DEAD_ZONE = 0.13;			// of the D-pad, in parts of its size
	const RUN_ZONE = 0.4;			// farther away from its middle, the player runs
	const DIAGONAL = 0.42;			// 0.38 = all eight directions are equally wide, more = narrower diagonals
	const TAP_TIME = 300, TAP_DISTANCE = 12;

	const byId = (id) => document.getElementById(id);
	const fingers = new Map();		// pointer id -> { keys, pad, look, x, y, time, moved }
	let layout = ANY_KEY;
	let tapTimer = 0;
	let game = { buttons() {}, look() {}, device() {} };

	function keyAt(x, y) {
		const key = document.elementFromPoint(x, y)?.closest('#touch .key');
		return key ? [key.dataset.button || key.id] : [];
	}

	function padKeys(x, y) {
		const box = byId('pad').getBoundingClientRect();
		x = (x - box.x) / box.width - 0.5;
		y = (y - box.y) / box.height - 0.5;
		const length = Math.hypot(x, y);
		if (length < DEAD_ZONE)
			return [];
		if (layout !== GAME)			// a menu would go to two directions at once
			return [Math.abs(x) > Math.abs(y) ? (x < 0 ? 'left' : 'right') : (y < 0 ? 'up' : 'down')];
		const keys = [];
		if (Math.abs(x) > DIAGONAL * length)
			keys.push(x < 0 ? 'left' : 'right');
		if (Math.abs(y) > DIAGONAL * length)
			keys.push(y < 0 ? 'up' : 'down');
		// Turning doesn't get faster, that would be hard to control
		if (length > RUN_ZONE && Math.abs(y) > DIAGONAL * length)
			keys.push('run');
		return keys;
	}

	function update() {
		const held = new Set();
		for (const finger of fingers.values())
			finger.keys.forEach((name) => held.add(name));
		let bits = 0;
		BUTTONS.forEach((name, bit) => {
			if (held.has(name))
				bits |= 1 << bit;
		});
		for (const key of document.querySelectorAll('#touch [id]'))
			key.classList.toggle('held', held.has(key.dataset.button || key.id));
		byId('pad').classList.toggle('run', held.has('run'));
		game.buttons(bits);
	}

	function onDown(event) {
		if (event.pointerType === 'mouse' && !document.body.classList.contains('touch'))
			return;
		event.preventDefault();
		// Without this, we'd only hear about the finger while it's on the key where it started.
		event.target.releasePointerCapture?.(event.pointerId);

		const finger = { keys: [], pad: false, look: false, x: event.clientX, y: event.clientY, time: event.timeStamp, moved: 0 };
		if (event.target.closest('#pad')) {
			finger.pad = true;
			finger.keys = padKeys(event.clientX, event.clientY);
		} else {
			finger.keys = keyAt(event.clientX, event.clientY);
			finger.look = finger.keys.length === 0 || finger.keys[0] === 'fire';
		}
		fingers.set(event.pointerId, finger);
		update();
	}

	function onMove(event) {
		const finger = fingers.get(event.pointerId);
		if (!finger)
			return;
		event.preventDefault();
		if (finger.pad)
			finger.keys = padKeys(event.clientX, event.clientY);
		else if (finger.look) {
			const x = event.clientX - finger.x, y = event.clientY - finger.y;
			finger.moved += Math.hypot(x, y);
			if (layout === GAME)
				game.look(x, y);
		} else
			finger.keys = keyAt(event.clientX, event.clientY);
		finger.x = event.clientX;
		finger.y = event.clientY;
		update();
	}

	function onUp(event) {
		const finger = fingers.get(event.pointerId);
		if (!finger)
			return;
		fingers.delete(event.pointerId);
		update();
		// "Press any key" means the picture, too
		if (layout === ANY_KEY && event.type === 'pointerup' && finger.look && !finger.keys.length
				&& finger.moved < TAP_DISTANCE && event.timeStamp - finger.time < TAP_TIME) {
			fingers.set('tap', { keys: ['fire'] });
			update();
			clearTimeout(tapTimer);
			tapTimer = setTimeout(releaseTap, 50);
		}
	}

	function releaseTap() {
		fingers.delete('tap');
		update();
	}

	function releaseAll() {
		fingers.clear();
		update();
	}

	return {
		init(functions) {
			game = functions;
			for (const id of ['view', 'touch'])
				byId(id).addEventListener('pointerdown', onDown);
			// SDL shall not see touches, and browsers shall not make mouse clicks out of them
			for (const type of ['touchstart', 'touchmove', 'touchend', 'touchcancel'])
				for (const id of ['view', 'touch'])
					byId(id).addEventListener(type, (event) => {
						event.preventDefault();
						event.stopPropagation();
					}, { capture: true, passive: false });
			window.addEventListener('pointermove', onMove, { passive: false });
			window.addEventListener('pointerup', onUp);
			window.addEventListener('pointercancel', onUp);
			window.addEventListener('blur', releaseAll);
			window.addEventListener('contextmenu', (event) => event.preventDefault());
		},

		setLayout(newLayout) {
			layout = newLayout;
			document.body.classList.toggle('game', layout === GAME);
			document.body.classList.toggle('menu', layout === MENU);
			document.body.classList.toggle('map', layout === MAP);
			releaseAll();			// or the key that opened the menu would stay held
		},

		setDevice(touch) {
			if (document.body.classList.contains('touch') !== touch) {
				document.body.classList.toggle('touch', touch);
				game.device(touch ? 1 : 0);
			}
		},
	};
})();

// Which device is in use? Known before the game starts, so that the page starts out right.
if (matchMedia('(pointer: coarse)').matches)
	document.body.classList.add('touch');
window.addEventListener('pointerdown', (event) => {
	if (event.pointerType === 'touch')
		Touch.setDevice(true);
}, true);
window.addEventListener('keydown', (event) => {
	if (!event.target.closest?.('#name'))		// (that's the keyboard on the screen)
		Touch.setDevice(false);
}, true);
