// Keeps saved games, settings and high scores in the browser's local storage.
// Part of Taradino's web version, based on that of Chocolate Duke3D.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game reads and writes files as usual. They are copied to its file system when it starts, and it calls store()
// after it has changed them, see WEB_StoreFiles.

'use strict';

// Every file is one entry of the local storage. That holds about 5 million characters for a whole web site, half of
// that in Safari, and 16 saved games can have 2 MB. So every character gets 15 bits, more than twice as much as with
// base64, and no half of a surrogate pair (0xd800 and above).
const Saves = (() => {
	const PREFIX = 'taradino.file.';
	const FIRST_CHAR = 0x20;
	const isOurs = (name) => /^(rottgam[0-9a-f]|config|sound|battle|scores)\.rot$/.test(name);
	const stored = new Map();		// what's in the local storage
	let failed = false;

	function pack(data) {
		const chars = new Uint16Array(Math.ceil(data.length * 8 / 15));
		let bits = 0, count = 0, n = 0;
		for (const byte of data) {
			bits = bits << 8 | byte;
			count += 8;
			if (count >= 15) {
				count -= 15;
				chars[n++] = FIRST_CHAR + (bits >> count);
				bits &= (1 << count) - 1;
			}
		}
		if (count)
			chars[n++] = FIRST_CHAR + (bits << (15 - count));
		let text = `${data.length}:`;
		for (let i = 0; i < n; i += 4096)
			text += String.fromCharCode(...chars.subarray(i, i + 4096));
		return text;
	}

	function unpack(text) {
		const start = text.indexOf(':') + 1;
		const size = Number(text.slice(0, start - 1));
		if (!start || !(size >= 0) || text.length - start !== Math.ceil(size * 8 / 15))
			throw new Error('damaged');
		const data = new Uint8Array(size);
		let bits = 0, count = 0, n = 0;
		for (let i = start; i < text.length; i++) {
			bits = bits << 15 | text.charCodeAt(i) - FIRST_CHAR;
			count += 15;
			while (count >= 8 && n < size) {
				count -= 8;
				data[n++] = bits >> count;
				bits &= (1 << count) - 1;
			}
		}
		return data;
	}

	return {
		restore(fs, folder) {
			try {
				for (const key of Object.keys(localStorage)) {
					const name = key.slice(PREFIX.length);
					if (!key.startsWith(PREFIX) || !isOurs(name))
						continue;
					try {
						const text = localStorage.getItem(key);
						fs.writeFile(folder + name, unpack(text));
						stored.set(name, text);
					} catch (error) {
						console.warn(`Couldn't restore ${name}:`, error);
					}
				}
			} catch (error) {
				console.warn("Can't use the local storage:", error);
			}
		},

		// False if something got lost. Then the previous version of the file stays. Only tells it once.
		store(fs, folder) {
			const names = fs.readdir(folder).filter(isOurs);
			let ok = true;
			try {
				for (const name of stored.keys())
					if (!names.includes(name)) {
						localStorage.removeItem(PREFIX + name);
						stored.delete(name);
					}
				for (const name of names) {
					const text = pack(fs.readFile(folder + name));
					if (stored.get(name) !== text) {
						localStorage.setItem(PREFIX + name, text);
						stored.set(name, text);
					}
				}
			} catch (error) {
				console.warn("Couldn't save:", error);
				ok = failed;
				failed = true;
			}
			return ok;
		},

		failed: () => failed,
	};
})();
