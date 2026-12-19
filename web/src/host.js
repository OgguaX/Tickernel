// Web host: owns the canvas and tracks its displayed size in physical pixels, and passes the page's input to the engine.
// The canvas starts at its displayed size; a later one is only recorded here, and tknBeginFramePtr applies it at the
// start of the next frame.
addToLibrary({
    $hostSize: '{ width: 0, height: 0 }',
    // The text input: a hidden textarea, focused while Lua takes text, so the browser's IME composes into it
    $hostTextArea: 'null',

    hostCreatePlatformContextPtr__deps: ['$tknPut', '$hostSize'],
    hostCreatePlatformContextPtr: () => {
        const canvas = document.getElementById('canvas');
        hostSize.width = Math.round(canvas.clientWidth * devicePixelRatio);
        hostSize.height = Math.round(canvas.clientHeight * devicePixelRatio);
        // The drawable size the attachments are created at, as Vulkan's platform context width and height
        canvas.width = hostSize.width;
        canvas.height = hostSize.height;
        // CSS size times devicePixelRatio: Safari has no 'device-pixel-content-box'
        new ResizeObserver(([entry]) => {
            hostSize.width = Math.round(entry.contentBoxSize[0].inlineSize * devicePixelRatio);
            hostSize.height = Math.round(entry.contentBoxSize[0].blockSize * devicePixelRatio);
        }).observe(canvas);
        return tknPut(canvas.getContext('webgpu'));
    },

    hostGetWidth__deps: ['$hostSize'],
    hostGetWidth: () => hostSize.width,
    hostGetHeight__deps: ['$hostSize'],
    hostGetHeight: () => hostSize.height,

    hostListenInput__deps: ['$hostTextArea', '$stringToNewUTF8', 'free', 'tknSetEngineKeyState', 'tknSetEngineMouseState',
        'tknSetEngineMousePosition', 'tknAddEngineScrollingDelta', 'tknAddEngineInputText'],
    hostListenInput: (pTknEngine) => {
        const canvas = document.getElementById('canvas');
        // KeyboardEvent.code of input.lua's keyCode 0, 1, ...
        const codes = [
            ...'ABCDEFGHIJKLMNOPQRSTUVWXYZ'.split('').map((letter) => `Key${letter}`),
            ...[...Array(10).keys()].map((digit) => `Digit${digit}`),
            'Enter', 'Escape', 'Backspace', 'Tab', 'Space', 'Minus', 'Equal', 'BracketLeft', 'BracketRight', 'Backslash',
            'Semicolon', 'Quote', 'Backquote', 'Comma', 'Period', 'Slash', 'CapsLock',
            ...[...Array(12).keys()].map((index) => `F${index + 1}`),
            'PrintScreen', 'ScrollLock', 'Pause', 'Insert', 'Home', 'PageUp', 'Delete', 'End', 'PageDown',
            'ArrowRight', 'ArrowLeft', 'ArrowDown', 'ArrowUp', 'NumLock',
            ...[...Array(10).keys()].map((digit) => `Numpad${digit}`),
            'NumpadDivide', 'NumpadMultiply', 'NumpadSubtract', 'NumpadAdd', 'NumpadEnter', 'NumpadDecimal',
        ];
        const keyCodes = new Map(codes.map((code, keyCode) => [code, keyCode]));
        // The keys whose default the page would act on: Lua acts on them, unless the IME composes with them
        const ownKeys = new Set(['Enter', 'NumpadEnter', 'Tab', 'Backspace', 'Space', 'ArrowRight', 'ArrowLeft', 'ArrowDown', 'ArrowUp', 'PageUp', 'PageDown', 'Home', 'End']);
        const onKey = (event, isDown) => {
            const keyCode = keyCodes.get(event.code);
            if (keyCode === undefined) return;
            _tknSetEngineKeyState(pTknEngine, keyCode, isDown);
            if (ownKeys.has(event.code) && !event.isComposing) event.preventDefault();
        };
        addEventListener('keydown', (event) => onKey(event, true));
        addEventListener('keyup', (event) => onKey(event, false));

        // input.lua's mousePositionNDC: from -1 at the left and top to 1 at the right and bottom
        const setMousePosition = (event) => {
            const rect = canvas.getBoundingClientRect();
            _tknSetEngineMousePosition(pTknEngine, (event.clientX - rect.left) / rect.width * 2 - 1, (event.clientY - rect.top) / rect.height * 2 - 1);
        };
        // MouseEvent.button is main, auxiliary (middle), secondary, back, forward: input.lua's mouseCode is left, right, middle, back, forward
        const mouseCodes = [0, 2, 1, 3, 4];
        canvas.addEventListener('mousedown', (event) => {
            setMousePosition(event);
            _tknSetEngineMouseState(pTknEngine, mouseCodes[event.button], true);
            // Keeps the text input focused
            event.preventDefault();
        });
        // Released anywhere, as a drag may leave the canvas
        addEventListener('mouseup', (event) => {
            setMousePosition(event);
            _tknSetEngineMouseState(pTknEngine, mouseCodes[event.button], false);
        });
        addEventListener('mousemove', setMousePosition);
        canvas.addEventListener('contextmenu', (event) => event.preventDefault());
        // As macOS's scrollingDelta: positive when the content moves right or down
        canvas.addEventListener('wheel', (event) => {
            _tknAddEngineScrollingDelta(pTknEngine, -event.deltaX, -event.deltaY);
            event.preventDefault();
        }, { passive: false });

        hostTextArea = document.createElement('textarea');
        hostTextArea.style.cssText = 'position: fixed; left: 0; top: 50%; width: 1px; height: 1px; opacity: 0; pointer-events: none; resize: none;';
        hostTextArea.autocapitalize = 'off';
        hostTextArea.spellcheck = false;
        document.body.appendChild(hostTextArea);
        // What is committed: Chrome ends a composition before its last input event, Safari after it
        const commit = (event) => {
            if (event.isComposing || hostTextArea.value === '') return;
            const pText = stringToNewUTF8(hostTextArea.value);
            _tknAddEngineInputText(pTknEngine, pText);
            _free(pText);
            hostTextArea.value = '';
        };
        hostTextArea.addEventListener('input', commit);
        hostTextArea.addEventListener('compositionend', commit);
    },

    // Focuses the text input while Lua takes text (input.imeEnabled)
    hostSetImeEnabled__deps: ['$hostTextArea'],
    hostSetImeEnabled: (imeEnabled) => {
        if (imeEnabled && document.activeElement !== hostTextArea) {
            hostTextArea.focus();
        } else if (!imeEnabled && document.activeElement === hostTextArea) {
            hostTextArea.blur();
        }
    },
});
