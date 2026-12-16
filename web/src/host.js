// Web host: owns the canvas and tracks its displayed size in physical pixels.
// The size is only recorded here; tknBeginFramePtr applies it at the start of the next frame.
addToLibrary({
    $hostSize: '{ width: 0, height: 0 }',

    hostCreatePlatformContextPtr__deps: ['$tknPut', '$hostSize'],
    hostCreatePlatformContextPtr: () => {
        const canvas = document.getElementById('canvas');
        hostSize.width = Math.round(canvas.clientWidth * devicePixelRatio);
        hostSize.height = Math.round(canvas.clientHeight * devicePixelRatio);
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
});
