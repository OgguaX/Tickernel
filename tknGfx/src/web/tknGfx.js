// Web implementation of tknGfx.h on top of the browser's WebGPU API, linked with --js-library. Shaders are reflected by
// tknWgslReflect (tknWgslReflect.js, linked with --pre-js). Every pointer exchanged with C is an index into tknHandles.

addToLibrary({
    $tknHandles: '[null]', // Index 0 is NULL
    $tknFreeHandles: '[]',

    $tknPut__deps: ['$tknHandles', '$tknFreeHandles'],
    $tknPut: (object) => {
        const handle = tknFreeHandles.length > 0 ? tknFreeHandles.pop() : tknHandles.length;
        tknHandles[handle] = object;
        return handle;
    },

    $tknGet__deps: ['$tknHandles'],
    $tknGet: (handle) => tknHandles[handle],

    $tknDrop__deps: ['$tknHandles', '$tknFreeHandles'],
    $tknDrop: (handle) => {
        tknHandles[handle] = null;
        tknFreeHandles.push(handle);
    },

    $tknFail: (message) => {
        abort(`tknGfx: ${message}`);
    },

    // WebGPU reports errors asynchronously; the first one is kept and turned into an abort here
    $tknCheckError__deps: ['$tknFail'],
    $tknCheckError: (tknGfx) => {
        if (tknGfx.errorMessage !== null) tknFail(`WebGPU error: ${tknGfx.errorMessage}`);
    },

    // ───────────── Enum value -> WebGPU string (indices are the explicit enum values in tknGfx.h) ─────────────
    // Indexed by the Vulkan values (assets/lua/tknConstants.lua)
    $tknTextureFormats: JSON.stringify({ 9: 'r8unorm', 37: 'rgba8unorm', 97: 'rgba16float', 126: 'depth32float', 127: 'stencil8', 145: 'bc7-rgba-unorm', 157: 'astc-4x4-unorm' }),
    // Of the formats of textures, the side in texels and the bytes of their texel blocks: one texel but for the compressed
    $tknTexelBlocks: JSON.stringify({ r8unorm: [1, 1], rgba8unorm: [1, 4], rgba16float: [1, 8], 'bc7-rgba-unorm': [4, 16], 'astc-4x4-unorm': [4, 16] }),
    // The optional features the compressed formats need
    $tknTextureFeatures: JSON.stringify({ 'bc7-rgba-unorm': 'texture-compression-bc', 'astc-4x4-unorm': 'texture-compression-astc' }),
    $tknFilters: JSON.stringify({ 1: 'linear' }),
    $tknAddressModes: JSON.stringify({ 2: 'clamp-to-edge' }),
    $tknBlendOperations: JSON.stringify({ 0: 'add' }),
    $tknBlendFactors: JSON.stringify({ 0: 'zero', 1: 'one', 6: 'src-alpha', 7: 'one-minus-src-alpha' }),
    // The types of format fields, by the VkFormat of one value: the vertex format of one value, 'x<count>' following for more
    $tknTypes: JSON.stringify({ 98: 'uint32', 99: 'sint32', 100: 'float32' }),
    $tknIndexFormats: JSON.stringify(['uint16', 'uint32']),
    $tknCullModes: JSON.stringify(['none', 'front', 'back']),
    $tknCompareFunctions: JSON.stringify(['never', 'less', 'equal', 'less-equal', 'greater', 'not-equal', 'greater-equal', 'always']),
    $tknLoadOps: JSON.stringify(['load', 'clear']),
    $tknStoreOps: JSON.stringify(['store', 'discard']),
    $tknStencilOperations: JSON.stringify({ 0: 'keep', 3: 'increment-clamp', 4: 'decrement-clamp' }),
    // Vulkan's guaranteed maxUniformBufferRange, within WebGPU's maxUniformBufferBindingSize: the size of the empty uniform
    // buffer, which must fit every uniform binding
    $tknMaxUniformBindingSize: '16384',

    // ───────────── Context / frame ─────────────
    // pPlatformContext: handle of a GPUCanvasContext, owned by the host
    // Adapter and device requests are asynchronous in WebGPU, so this function is async:
    // with -sASYNCIFY the C caller waits here as if it were an ordinary blocking call.
    tknCreateGfxPtr__deps: ['$tknGet', '$tknPut', '$tknFail', '$tknMaxUniformBindingSize', '$tknCreateAttachmentTexture', '$tknTextureFeatures'],
    tknCreateGfxPtr__async: 'auto',
    tknCreateGfxPtr: async (pPlatformContext) => {
        const canvasContext = tknGet(pPlatformContext);
        const gpu = navigator.gpu; // Vulkan: VkInstance, created by the host
        if (!gpu) tknFail('WebGPU is not supported by this browser');

        // Pick a GPU (Vulkan: choose a VkPhysicalDevice)
        const adapter = await gpu.requestAdapter({ powerPreference: 'high-performance' });
        if (adapter === null) tknFail('no WebGPU adapter available');

        // Create the device and its queue (Vulkan: vkCreateDevice + vkGetDeviceQueue), with the texture compressions the
        // adapter has: desktop GPUs have BC, mobile ones ASTC, Apple's both
        const requiredFeatures = Object.values(tknTextureFeatures).filter((feature) => adapter.features.has(feature));
        const device = await adapter.requestDevice({ requiredFeatures });

        // Configure the swapchain (Vulkan: vkCreateSwapchainKHR). Its size is the canvas size.
        const format = gpu.getPreferredCanvasFormat();
        canvasContext.configure({ device, format, alphaMode: 'opaque' });

        const tknGfx = {
            device,
            canvasContext,
            swapchainAttachment: tknPut({ format, view: null }),
            attachments: new Set(),
            retiredBuffers: [], // Buffers replaced by tknWriteBuffer, destroyed once the frame is submitted
            errorMessage: null,
        };
        // Validation errors (Vulkan: validation layer callback); the first one is kept and reported later
        device.addEventListener('uncapturederror', (event) => {
            tknGfx.errorMessage ??= event.error.message;
        });
        device.lost.then((info) => {
            if (info.reason !== 'destroyed') tknGfx.errorMessage ??= `device lost: ${info.message}`;
        });
        // What the bind groups of a destroyed resource are rebound to: a texture binding takes a depth texture or not as its
        // sample type says (Vulkan: one color image serves both)
        tknGfx.emptyUniformBuffer = {
            buffer: device.createBuffer({ size: tknMaxUniformBindingSize, usage: GPUBufferUsage.UNIFORM }),
            bindGroups: new Set(),
        };
        tknGfx.emptySampler = { sampler: device.createSampler(), bindGroups: new Set() };
        tknGfx.emptyAttachments = {};
        for (const [sampleType, format] of [['float', 'rgba8unorm'], ['depth', 'depth32float']]) {
            tknGfx.emptyAttachments[sampleType] = { format, texture: null, view: null, bindGroups: new Set() };
            tknCreateAttachmentTexture(tknGfx, tknGfx.emptyAttachments[sampleType], 1, 1);
        }
        return tknPut(tknGfx);
    },

    tknDestroyGfxPtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyGfxPtr: (pTknGfx) => {
        const tknGfx = tknGet(pTknGfx);
        tknGfx.canvasContext.unconfigure();
        tknGfx.device.destroy();
        tknDrop(tknGfx.swapchainAttachment);
        tknDrop(pTknGfx);
    },

    // The size is applied before anything is rendered, so no frame is drawn at a stale size
    // (Vulkan: recreate the swapchain)
    tknBeginFramePtr__deps: ['$tknGet', '$tknCheckError', '$tknCreateAttachmentTexture', '$tknRebuildBindGroup'],
    tknBeginFramePtr: (pTknGfx, width, height) => {
        const tknGfx = tknGet(pTknGfx);
        tknCheckError(tknGfx);
        const canvas = tknGfx.canvasContext.canvas;
        if (canvas.width !== width || canvas.height !== height) {
            canvas.width = width;
            canvas.height = height;
            for (const attachment of tknGfx.attachments) {
                attachment.texture.destroy();
                tknCreateAttachmentTexture(tknGfx, attachment, width, height);
                for (const bindGroup of attachment.bindGroups) tknRebuildBindGroup(tknGfx, bindGroup);
            }
        }
        // Vulkan: vkAcquireNextImageKHR
        tknGet(tknGfx.swapchainAttachment).view = tknGfx.canvasContext.getCurrentTexture().createView();
        tknGfx.encoder = tknGfx.device.createCommandEncoder();
    },

    // Presenting is implicit: the browser shows the canvas once control returns to the event loop
    tknEndFramePtr__deps: ['$tknGet', '$tknCheckError'],
    tknEndFramePtr: (pTknGfx) => {
        const tknGfx = tknGet(pTknGfx);
        tknGfx.device.queue.submit([tknGfx.encoder.finish()]);
        for (const buffer of tknGfx.retiredBuffers) buffer.destroy();
        tknGfx.retiredBuffers = [];
        tknCheckError(tknGfx);
    },

    // ───────────── Attachment ─────────────
    $tknCreateAttachmentTexture: (tknGfx, attachment, width, height) => {
        attachment.texture = tknGfx.device.createTexture({
            size: [width, height],
            format: attachment.format,
            usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING,
        });
        attachment.view = attachment.texture.createView();
    },

    tknGetSwapchainAttachmentPtr__deps: ['$tknGet'],
    tknGetSwapchainAttachmentPtr: (pTknGfx) => tknGet(pTknGfx).swapchainAttachment,

    tknCreateAttachmentPtr__deps: ['$tknGet', '$tknPut', '$tknTextureFormats', '$tknCreateAttachmentTexture'],
    tknCreateAttachmentPtr: (pTknGfx, textureFormat) => {
        const tknGfx = tknGet(pTknGfx);
        const attachment = { format: tknTextureFormats[textureFormat], texture: null, view: null, bindGroups: new Set() };
        const canvas = tknGfx.canvasContext.canvas;
        tknCreateAttachmentTexture(tknGfx, attachment, canvas.width, canvas.height);
        tknGfx.attachments.add(attachment);
        return tknPut(attachment);
    },

    // The bind groups that sample it sample an empty texture from then on
    tknDestroyAttachmentPtr__deps: ['$tknGet', '$tknDrop', '$tknUnbindResource'],
    tknDestroyAttachmentPtr: (pTknGfx, pAttachment) => {
        const tknGfx = tknGet(pTknGfx);
        const attachment = tknGet(pAttachment);
        tknUnbindResource(tknGfx, attachment);
        attachment.texture.destroy();
        tknGfx.attachments.delete(attachment);
        tknDrop(pAttachment);
    },

    // ───────────── Texture and sampler ─────────────
    tknIsTextureFormatSupported__deps: ['$tknGet', '$tknTextureFormats', '$tknTextureFeatures'],
    tknIsTextureFormatSupported: (pTknGfx, textureFormat) => {
        const feature = tknTextureFeatures[tknTextureFormats[textureFormat]];
        return feature === undefined || tknGet(pTknGfx).device.features.has(feature);
    },

    // The bytes of the blocks of a width x height rectangle, which is of whole blocks
    $tknGetTexelsSize__deps: ['$tknFail', '$tknTexelBlocks'],
    $tknGetTexelsSize: (format, x, y, width, height) => {
        const [blockSide, blockSize] = tknTexelBlocks[format];
        if ([x, y, width, height].some((value) => value % blockSide !== 0)) tknFail(`${width} x ${height} texels at ${x}, ${y} are not whole blocks of ${blockSide} x ${blockSide} texels of ${format}`);
        return (width / blockSide) * (height / blockSide) * blockSize;
    },

    // Sampled as an attachment is, so the bind groups treat both alike
    tknCreateTexturePtr__deps: ['$tknGet', '$tknPut', '$tknTextureFormats', '$tknGetTexelsSize'],
    tknCreateTexturePtr: (pTknGfx, textureFormat, width, height) => {
        const format = tknTextureFormats[textureFormat];
        tknGetTexelsSize(format, 0, 0, width, height);
        const texture = tknGet(pTknGfx).device.createTexture({ size: [width, height], format, usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
        return tknPut({ format, texture, view: texture.createView(), bindGroups: new Set() });
    },

    // The bind groups that sample it sample an empty texture from then on
    tknDestroyTexturePtr__deps: ['$tknGet', '$tknDrop', '$tknUnbindResource'],
    tknDestroyTexturePtr: (pTknGfx, pTexture) => {
        const texture = tknGet(pTexture);
        tknUnbindResource(tknGet(pTknGfx), texture);
        texture.texture.destroy();
        tknDrop(pTexture);
    },

    // Rows of blocks: rowsPerImage counts them
    tknUpdateTexturePtr__deps: ['$tknGet', '$tknFail', '$tknTexelBlocks', '$tknGetTexelsSize', '$HEAPU8'],
    tknUpdateTexturePtr: (pTknGfx, pTexture, x, y, width, height, data, size) => {
        const texture = tknGet(pTexture);
        const expectedSize = tknGetTexelsSize(texture.format, x, y, width, height);
        if (size !== expectedSize) tknFail(`texture update of ${size} bytes, ${width} x ${height} texels are ${expectedSize}`);
        if (size === 0) return;
        const [blockSide, blockSize] = tknTexelBlocks[texture.format];
        const layout = { bytesPerRow: (width / blockSide) * blockSize, rowsPerImage: height / blockSide };
        tknGet(pTknGfx).device.queue.writeTexture({ texture: texture.texture, origin: [x, y] }, HEAPU8.subarray(data, data + size), layout, [width, height]);
    },

    tknCreateSamplerPtr__deps: ['$tknGet', '$tknPut', '$tknFilters', '$tknAddressModes'],
    tknCreateSamplerPtr: (pTknGfx, magFilter, minFilter, addressModeU, addressModeV) => {
        const sampler = tknGet(pTknGfx).device.createSampler({
            magFilter: tknFilters[magFilter],
            minFilter: tknFilters[minFilter],
            addressModeU: tknAddressModes[addressModeU],
            addressModeV: tknAddressModes[addressModeV],
        });
        return tknPut({ sampler, bindGroups: new Set() });
    },

    // The bind groups that use it use the empty sampler from then on
    tknDestroySamplerPtr__deps: ['$tknGet', '$tknDrop', '$tknUnbindResource'],
    tknDestroySamplerPtr: (pTknGfx, pSampler) => {
        tknUnbindResource(tknGet(pTknGfx), tknGet(pSampler));
        tknDrop(pSampler);
    },

    // ───────────── Format ─────────────
    // An element is its fields' values one after another, of 4 bytes each
    tknCreateFormatPtr__deps: ['$tknPut', '$tknFail', '$tknTypes', '$HEAPU32'],
    tknCreateFormatPtr: (pTknGfx, fieldCount, types, counts) => {
        const fields = [];
        let valueCount = 0;
        for (let fieldIndex = 0; fieldIndex < fieldCount; fieldIndex++) {
            const type = tknTypes[HEAPU32[(types >> 2) + fieldIndex]] ?? tknFail(`field ${fieldIndex} has no type ${HEAPU32[(types >> 2) + fieldIndex]}`);
            const count = HEAPU32[(counts >> 2) + fieldIndex];
            fields.push({ type, count });
            valueCount += count;
        }
        return tknPut({ fields, valueCount, stride: 4 * valueCount });
    },

    tknDestroyFormatPtr__deps: ['$tknDrop'],
    tknDestroyFormatPtr: (pTknGfx, pFormat) => {
        tknDrop(pFormat);
    },

    // The bytes of elementCount elements of format, from their values (doubles). An integer field keeps the low 32 bits
    // of the value, as string.pack: storing into a Uint32Array wraps it so.
    $tknPackElements__deps: ['$HEAPF64'],
    $tknPackElements: (format, elementCount, values) => {
        const valueTotal = format.valueCount * elementCount;
        const floats = new Float32Array(valueTotal);
        const integers = new Uint32Array(floats.buffer);
        const firstValue = values >> 3;
        let valueIndex = 0;
        for (let elementIndex = 0; elementIndex < elementCount; elementIndex++) {
            for (const { type, count } of format.fields) {
                const target = type === 'float32' ? floats : integers;
                for (let componentIndex = 0; componentIndex < count; componentIndex++, valueIndex++) {
                    target[valueIndex] = HEAPF64[firstValue + valueIndex];
                }
            }
        }
        return new Uint8Array(floats.buffer);
    },

    // ───────────── Uniform buffer ─────────────
    tknCreateUniformBufferPtr__deps: ['$tknGet', '$tknPut'],
    tknCreateUniformBufferPtr: (pTknGfx, pFormat) => {
        const format = tknGet(pFormat);
        const usage = GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST;
        // The size of the WGSL struct, which WGSL rounds up to 16 bytes, as on Vulkan (tknUniformBuffer.c)
        const buffer = tknGet(pTknGfx).device.createBuffer({ size: Math.ceil(format.stride / 16) * 16, usage });
        const uniformBuffer = { format, buffer, bindGroups: new Set() };
        return tknPut(uniformBuffer);
    },

    // The bind groups that read it read the empty uniform buffer from then on
    tknDestroyUniformBufferPtr__deps: ['$tknGet', '$tknDrop', '$tknUnbindResource'],
    tknDestroyUniformBufferPtr: (pTknGfx, pUniformBuffer) => {
        const uniformBuffer = tknGet(pUniformBuffer);
        tknUnbindResource(tknGet(pTknGfx), uniformBuffer);
        uniformBuffer.buffer.destroy();
        tknDrop(pUniformBuffer);
    },

    // The data is copied now and is visible to the GPU work submitted after this call
    tknUpdateUniformBufferPtr__deps: ['$tknGet', '$tknPackElements'],
    tknUpdateUniformBufferPtr: (pTknGfx, pUniformBuffer, values) => {
        const uniformBuffer = tknGet(pUniformBuffer);
        tknGet(pTknGfx).device.queue.writeBuffer(uniformBuffer.buffer, 0, tknPackElements(uniformBuffer.format, 1, values));
    },

    // ───────────── Shader ─────────────
    // The Web runs the WGSL and reflects it for the bind group layouts and the pipelines
    $tknShaderFormat: 0, // The C string "wgsl", made on the first call
    tknGetShaderFormat__deps: ['$tknShaderFormat', '$stringToNewUTF8'],
    tknGetShaderFormat: () => tknShaderFormat ||= stringToNewUTF8('wgsl'),

    tknCreateShaderPtr__deps: ['$tknGet', '$tknPut', '$UTF8ToString'],
    tknCreateShaderPtr: (pTknGfx, codePtr, codeSize) => {
        const code = UTF8ToString(codePtr, codeSize);
        return tknPut({ module: tknGet(pTknGfx).device.createShaderModule({ code }), entryPoints: tknWgslReflect(code).entryPoints });
    },

    tknDestroyShaderPtr__deps: ['$tknDrop'],
    tknDestroyShaderPtr: (pTknGfx, pShader) => tknDrop(pShader),

    // ───────────── Mesh and instance buffer ─────────────
    // A new empty buffer of at least size bytes and twice the old one's size. The old one is destroyed after the frame
    // is submitted, so the draws recorded before keep it.
    $tknGrowBuffer: (tknGfx, buffer, usage, size) => {
        if (buffer !== null) tknGfx.retiredBuffers.push(buffer);
        return tknGfx.device.createBuffer({ size: buffer === null ? size : Math.max(size, buffer.size * 2), usage: usage | GPUBufferUsage.COPY_DST });
    },

    // writeBuffer of bytes into a buffer that grows (tknGrowBuffer). writeBuffer needs a multiple of 4 bytes.
    $tknWriteBuffer__deps: ['$tknGrowBuffer'],
    $tknWriteBuffer: (tknGfx, buffer, usage, bytes) => {
        if (bytes.length === 0) return buffer;
        const paddedSize = (bytes.length + 3) & ~3;
        if (buffer === null || paddedSize > buffer.size) buffer = tknGrowBuffer(tknGfx, buffer, usage, paddedSize);
        if (paddedSize !== bytes.length) {
            const paddedBytes = new Uint8Array(paddedSize);
            paddedBytes.set(bytes);
            bytes = paddedBytes;
        }
        tknGfx.device.queue.writeBuffer(buffer, 0, bytes);
        return buffer;
    },

    // indexFormat is a VkIndexType
    tknCreateMeshPtr__deps: ['$tknGet', '$tknPut', '$tknIndexFormats', 'tknUpdateMeshPtr'],
    tknCreateMeshPtr: (pTknGfx, pVertexFormat, vertexCount, vertices, indexFormat, indexCount, indices) => {
        const mesh = { format: tknGet(pVertexFormat), vertexBuffer: null, indexBuffer: null, indexFormat: tknIndexFormats[indexFormat], indexCount: 0 };
        const pMesh = tknPut(mesh);
        _tknUpdateMeshPtr(pTknGfx, pMesh, vertexCount, vertices, indexCount, indices);
        return pMesh;
    },

    tknDestroyMeshPtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyMeshPtr: (pTknGfx, pMesh) => {
        const mesh = tknGet(pMesh);
        mesh.vertexBuffer?.destroy();
        mesh.indexBuffer?.destroy();
        tknDrop(pMesh);
    },

    tknUpdateMeshPtr__deps: ['$tknGet', '$tknWriteBuffer', '$tknPackElements', '$HEAPU32'],
    tknUpdateMeshPtr: (pTknGfx, pMesh, vertexCount, vertices, indexCount, indices) => {
        const tknGfx = tknGet(pTknGfx);
        const mesh = tknGet(pMesh);
        mesh.vertexBuffer = tknWriteBuffer(tknGfx, mesh.vertexBuffer, GPUBufferUsage.VERTEX, tknPackElements(mesh.format, vertexCount, vertices));
        const indexArray = HEAPU32.subarray(indices >> 2, (indices >> 2) + indexCount);
        const indexBytes = new Uint8Array((mesh.indexFormat === 'uint16' ? Uint16Array.from(indexArray) : indexArray.slice()).buffer);
        mesh.indexBuffer = tknWriteBuffer(tknGfx, mesh.indexBuffer, GPUBufferUsage.INDEX, indexBytes);
        mesh.indexCount = indexCount;
    },

    tknCreateInstancePtr__deps: ['$tknGet', '$tknPut', 'tknUpdateInstancePtr'],
    tknCreateInstancePtr: (pTknGfx, pInstanceFormat, instanceCount, instances) => {
        const instance = { format: tknGet(pInstanceFormat), buffer: null, instanceCount: 0 };
        const pInstance = tknPut(instance);
        _tknUpdateInstancePtr(pTknGfx, pInstance, instanceCount, 0, instanceCount, instances);
        return pInstance;
    },

    tknDestroyInstancePtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyInstancePtr: (pTknGfx, pInstance) => {
        const instance = tknGet(pInstance);
        instance.buffer?.destroy();
        tknDrop(pInstance);
    },

    // writeBuffer at the offset of firstInstance. A buffer that grows keeps the instances written before: they are copied
    // from the old one, in a submit ahead of the writeBuffer.
    tknUpdateInstancePtr__deps: ['$tknGet', '$tknFail', '$tknGrowBuffer', '$tknPackElements'],
    tknUpdateInstancePtr: (pTknGfx, pInstance, instanceCount, firstInstance, writeCount, instances) => {
        const tknGfx = tknGet(pTknGfx);
        const instance = tknGet(pInstance);
        if (firstInstance + writeCount > instanceCount) tknFail(`Instances ${firstInstance} to ${firstInstance + writeCount} written past the instance count ${instanceCount}`);
        const stride = instance.format.stride;
        if (stride * instanceCount > (instance.buffer?.size ?? 0)) {
            const oldBuffer = instance.buffer;
            instance.buffer = tknGrowBuffer(tknGfx, oldBuffer, GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_SRC, stride * instanceCount);
            if (instance.instanceCount !== 0) {
                const encoder = tknGfx.device.createCommandEncoder();
                encoder.copyBufferToBuffer(oldBuffer, 0, instance.buffer, 0, stride * instance.instanceCount);
                tknGfx.device.queue.submit([encoder.finish()]);
            }
        }
        if (writeCount !== 0) tknGfx.device.queue.writeBuffer(instance.buffer, stride * firstInstance, tknPackElements(instance.format, writeCount, instances));
        instance.instanceCount = instanceCount;
    },

    // ───────────── Bind group ─────────────
    // The layout merges every entry point of every shader: a binding is visible to each stage that uses it, and a uniform
    // buffer needs the size of the largest struct read from it, rounded up to 16 bytes as Vulkan needs (tint reads uniforms
    // as whole vec4s), so that the same buffers are accepted on every platform.
    tknCreateBindGroupLayoutPtr__deps: ['$tknGet', '$tknPut', '$tknFail', '$tknMaxUniformBindingSize', '$HEAPU32'],
    tknCreateBindGroupLayoutPtr: (pTknGfx, shaderCount, shaderPtrs, group) => {
        const entries = new Map();
        for (let shaderIndex = 0; shaderIndex < shaderCount; shaderIndex++) {
            for (const entryPoint of tknGet(HEAPU32[(shaderPtrs >> 2) + shaderIndex]).entryPoints) {
                for (const binding of entryPoint.bindings) {
                    if (binding.group !== group) continue;
                    if (binding.unsupported) tknFail(`Binding ${binding.binding} of group ${group} is neither a uniform buffer, a texture nor a sampler`);
                    let entry = entries.get(binding.binding);
                    if (entry === undefined) {
                        entry = { binding: binding.binding, visibility: 0 };
                        if (binding.buffer) entry.buffer = { type: 'uniform', minBindingSize: 0 };
                        else if (binding.sampler) entry.sampler = binding.sampler;
                        else entry.texture = binding.texture;
                        entries.set(binding.binding, entry);
                    } else if (!entry.buffer !== !binding.buffer || !entry.sampler !== !binding.sampler) {
                        tknFail(`Binding ${binding.binding} of group ${group} has different types in the shaders`);
                    }
                    entry.visibility |= GPUShaderStage[entryPoint.stage.toUpperCase()];
                    if (binding.buffer) entry.buffer.minBindingSize = Math.max(entry.buffer.minBindingSize, Math.ceil(binding.buffer.size / 16) * 16);
                }
            }
        }
        for (const entry of entries.values()) {
            if (entry.buffer && entry.buffer.minBindingSize > tknMaxUniformBindingSize) {
                tknFail(`Binding ${entry.binding} of group ${group} reads ${entry.buffer.minBindingSize} bytes, more than ${tknMaxUniformBindingSize}`);
            }
        }
        // The entries tell a bind group which empty resource replaces a destroyed one
        return tknPut({ layout: tknGet(pTknGfx).device.createBindGroupLayout({ entries: [...entries.values()] }), entries });
    },

    tknDestroyBindGroupLayoutPtr__deps: ['$tknDrop'],
    tknDestroyBindGroupLayoutPtr: (pTknGfx, pBindGroupLayout) => tknDrop(pBindGroupLayout),

    // Bind groups are rebuilt when the attachments they reference are resized or destroyed
    $tknRebuildBindGroup: (tknGfx, bindGroup) => {
        bindGroup.bindGroup = tknGfx.device.createBindGroup({
            layout: bindGroup.layout.layout,
            entries: bindGroup.entries.map(({ binding, resource }) => ({
                binding,
                resource: resource.buffer ? { buffer: resource.buffer } : (resource.sampler ?? resource.view),
            })),
        });
    },

    // Rebinds every entry of the bind groups that use the resource to its empty resource, for the resource to be destroyed
    $tknUnbindResource__deps: ['$tknRebuildBindGroup'],
    $tknUnbindResource: (tknGfx, resource) => {
        for (const bindGroup of resource.bindGroups) {
            for (const entry of bindGroup.entries) {
                if (entry.resource !== resource) continue;
                const layoutEntry = bindGroup.layout.entries.get(entry.binding);
                if (layoutEntry.buffer) entry.resource = tknGfx.emptyUniformBuffer;
                else if (layoutEntry.sampler) entry.resource = tknGfx.emptySampler;
                else entry.resource = tknGfx.emptyAttachments[layoutEntry.texture.sampleType];
                entry.resource.bindGroups.add(bindGroup);
            }
            tknRebuildBindGroup(tknGfx, bindGroup);
        }
    },

    tknCreateBindGroupPtr__deps: ['$tknGet', '$tknPut', '$tknRebuildBindGroup', '$HEAPU32'],
    tknCreateBindGroupPtr: (pTknGfx, pBindGroupLayout, entryCount, bindings, resourcePtrs) => {
        const bindGroup = { layout: tknGet(pBindGroupLayout), entries: [], bindGroup: null };
        for (let entryIndex = 0; entryIndex < entryCount; entryIndex++) {
            const resource = tknGet(HEAPU32[(resourcePtrs >> 2) + entryIndex]);
            resource.bindGroups.add(bindGroup);
            bindGroup.entries.push({ binding: HEAPU32[(bindings >> 2) + entryIndex], resource });
        }
        tknRebuildBindGroup(tknGet(pTknGfx), bindGroup);
        return tknPut(bindGroup);
    },

    tknDestroyBindGroupPtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyBindGroupPtr: (pTknGfx, pBindGroup) => {
        const bindGroup = tknGet(pBindGroup);
        for (const { resource } of bindGroup.entries) resource.bindGroups.delete(bindGroup);
        tknDrop(pBindGroup);
    },

    // ───────────── Pipeline ─────────────
    tknCreatePipelinePtr__deps: ['$tknGet', '$tknPut', '$tknFail', '$tknCullModes', '$tknCompareFunctions', '$tknStencilOperations', '$tknBlendOperations', '$tknBlendFactors', '$UTF8ToString', '$HEAPU8', '$HEAPU32'],
    // Slot 0 is the mesh's vertex buffer, slot 1 the instance buffer. The fields of the formats are at @location 0, 1, ...
    tknCreatePipelinePtr: (pTknGfx, pShader, vertexEntryPoint, fragmentEntryPoint, pVertexFormat, pInstanceFormat,
        bindGroupLayoutCount, bindGroupLayoutPtrs, colorAttachmentCount, colorAttachmentPtrs, blendEnableds, blends, cullMode, pDepthStencilAttachment, depthWriteEnabled, depthCompareFunction, stencilCompareFunction, stencilPassOperation) => {
        const device = tknGet(pTknGfx).device;
        const shader = tknGet(pShader);
        const module = shader.module;
        let shaderLocation = 0;
        const bufferLayout = (pFormat, stepMode) => {
            if (pFormat === 0) return null;
            const format = tknGet(pFormat);
            const attributes = [];
            let offset = 0;
            for (const { type, count } of format.fields) {
                if (count < 1 || count > 4) tknFail(`a vertex attribute of ${count} values, at most 4`);
                attributes.push({ shaderLocation: shaderLocation++, format: count === 1 ? type : `${type}x${count}`, offset });
                offset += 4 * count;
            }
            return { arrayStride: format.stride, stepMode, attributes };
        };
        const buffers = [bufferLayout(pVertexFormat, 'vertex'), bufferLayout(pInstanceFormat, 'instance')];
        const bindGroupLayouts = [];
        for (let layoutIndex = 0; layoutIndex < bindGroupLayoutCount; layoutIndex++) {
            bindGroupLayouts.push(tknGet(HEAPU32[(bindGroupLayoutPtrs >> 2) + layoutIndex]).layout);
        }
        const targets = [];
        const blendComponent = (first) => ({
            operation: tknBlendOperations[HEAPU32[(blends >> 2) + first]],
            srcFactor: tknBlendFactors[HEAPU32[(blends >> 2) + first + 1]],
            dstFactor: tknBlendFactors[HEAPU32[(blends >> 2) + first + 2]],
        });
        for (let attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++) {
            const target = { format: tknGet(HEAPU32[(colorAttachmentPtrs >> 2) + attachmentIndex]).format };
            // A C bool is one byte
            if (HEAPU8[blendEnableds + attachmentIndex] !== 0) target.blend = { color: blendComponent(6 * attachmentIndex), alpha: blendComponent(6 * attachmentIndex + 3) };
            targets.push(target);
        }
        const descriptor = {
            layout: device.createPipelineLayout({ bindGroupLayouts }),
            vertex: { module, entryPoint: UTF8ToString(vertexEntryPoint), buffers },
            fragment: { module, entryPoint: UTF8ToString(fragmentEntryPoint), targets },
            primitive: { cullMode: tknCullModes[cullMode] },
        };
        // WebGPU takes the depth state only for a format with depth, the stencil state only for one with stencil
        if (pDepthStencilAttachment !== 0) {
            const format = tknGet(pDepthStencilAttachment).format;
            descriptor.depthStencil = { format };
            if (format === 'depth32float') {
                descriptor.depthStencil.depthWriteEnabled = depthWriteEnabled !== 0;
                descriptor.depthStencil.depthCompare = tknCompareFunctions[depthCompareFunction];
            } else {
                const face = { compare: tknCompareFunctions[stencilCompareFunction], passOp: tknStencilOperations[stencilPassOperation] };
                descriptor.depthStencil.stencilFront = face;
                descriptor.depthStencil.stencilBack = face;
            }
        }
        return tknPut(device.createRenderPipeline(descriptor));
    },

    tknDestroyPipelinePtr__deps: ['$tknDrop'],
    tknDestroyPipelinePtr: (pTknGfx, pPipeline) => tknDrop(pPipeline),

    // ───────────── Command recording ─────────────
    tknBeginRenderPassPtr__deps: ['$tknGet', '$tknLoadOps', '$tknStoreOps', '$HEAPU32', '$HEAPF32'],
    tknBeginRenderPassPtr: (pTknGfx, colorAttachmentCount, colorAttachmentPtrs, colorLoadOps, colorStoreOps, clearColors,
        pDepthStencilAttachment, depthLoadOp, depthStoreOp, depthClearValue, stencilLoadOp, stencilStoreOp, stencilClearValue) => {
        const tknGfx = tknGet(pTknGfx);
        const colorAttachments = [];
        for (let attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++) {
            const color = (clearColors >> 2) + attachmentIndex * 4;
            colorAttachments.push({
                view: tknGet(HEAPU32[(colorAttachmentPtrs >> 2) + attachmentIndex]).view,
                loadOp: tknLoadOps[HEAPU32[(colorLoadOps >> 2) + attachmentIndex]],
                storeOp: tknStoreOps[HEAPU32[(colorStoreOps >> 2) + attachmentIndex]],
                clearValue: [HEAPF32[color], HEAPF32[color + 1], HEAPF32[color + 2], HEAPF32[color + 3]],
            });
        }
        const descriptor = { colorAttachments };
        if (pDepthStencilAttachment !== 0) {
            const attachment = tknGet(pDepthStencilAttachment);
            descriptor.depthStencilAttachment = { view: attachment.view };
            if (attachment.format === 'depth32float') {
                Object.assign(descriptor.depthStencilAttachment, { depthLoadOp: tknLoadOps[depthLoadOp], depthStoreOp: tknStoreOps[depthStoreOp], depthClearValue });
            } else {
                Object.assign(descriptor.depthStencilAttachment, { stencilLoadOp: tknLoadOps[stencilLoadOp], stencilStoreOp: tknStoreOps[stencilStoreOp], stencilClearValue });
            }
        }
        tknGfx.pass = tknGfx.encoder.beginRenderPass(descriptor);
    },

    tknEndRenderPassPtr__deps: ['$tknGet'],
    tknEndRenderPassPtr: (pTknGfx) => {
        tknGet(pTknGfx).pass.end();
    },

    tknSetPipelinePtr__deps: ['$tknGet'],
    tknSetPipelinePtr: (pTknGfx, pPipeline) => {
        tknGet(pTknGfx).pass.setPipeline(tknGet(pPipeline));
    },

    tknSetStencilReferencePtr__deps: ['$tknGet'],
    tknSetStencilReferencePtr: (pTknGfx, reference) => {
        tknGet(pTknGfx).pass.setStencilReference(reference);
    },

    tknSetBindGroupPtr__deps: ['$tknGet'],
    tknSetBindGroupPtr: (pTknGfx, groupIndex, pBindGroup) => {
        tknGet(pTknGfx).pass.setBindGroup(groupIndex, tknGet(pBindGroup).bindGroup);
    },

    tknDrawPtr__deps: ['$tknGet'],
    tknDrawPtr: (pTknGfx, vertexCount, instanceCount) => {
        tknGet(pTknGfx).pass.draw(vertexCount, instanceCount);
    },

    tknDrawMeshPtr__deps: ['$tknGet'],
    tknDrawMeshPtr: (pTknGfx, pMesh, pInstance) => {
        const pass = tknGet(pTknGfx).pass;
        const mesh = tknGet(pMesh);
        // An empty mesh or instance buffer may have no buffer yet: there is nothing to draw
        if (mesh.indexCount === 0 || (pInstance !== 0 && tknGet(pInstance).instanceCount === 0)) return;
        pass.setVertexBuffer(0, mesh.vertexBuffer);
        pass.setIndexBuffer(mesh.indexBuffer, mesh.indexFormat);
        if (pInstance === 0) {
            pass.drawIndexed(mesh.indexCount);
        } else {
            const instance = tknGet(pInstance);
            pass.setVertexBuffer(1, instance.buffer);
            pass.drawIndexed(mesh.indexCount, instance.instanceCount);
        }
    },
});
