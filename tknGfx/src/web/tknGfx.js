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
    $tknTextureFormats: JSON.stringify({ 37: 'rgba8unorm', 97: 'rgba16float', 126: 'depth32float' }),
    // The 32-bit vertex formats, by VkFormat
    $tknVertexFormats: JSON.stringify({
        98: 'uint32', 99: 'sint32', 100: 'float32', 101: 'uint32x2', 102: 'sint32x2', 103: 'float32x2',
        104: 'uint32x3', 105: 'sint32x3', 106: 'float32x3', 107: 'uint32x4', 108: 'sint32x4', 109: 'float32x4',
    }),
    $tknIndexFormats: JSON.stringify(['uint16', 'uint32']),
    $tknCullModes: JSON.stringify(['none', 'front', 'back']),
    $tknCompareFunctions: JSON.stringify(['never', 'less', 'equal', 'less-equal', 'greater', 'not-equal', 'greater-equal', 'always']),
    $tknLoadOps: JSON.stringify(['load', 'clear']),
    $tknStoreOps: JSON.stringify(['store', 'discard']),
    // Vulkan's guaranteed maxUniformBufferRange, within WebGPU's maxUniformBufferBindingSize: the size of the empty uniform
    // buffer, which must fit every uniform binding
    $tknMaxUniformBindingSize: '16384',

    // ───────────── Context / frame ─────────────
    // pPlatformContext: handle of a GPUCanvasContext, owned by the host
    // Adapter and device requests are asynchronous in WebGPU, so this function is async:
    // with -sASYNCIFY the C caller waits here as if it were an ordinary blocking call.
    tknCreateGfxPtr__deps: ['$tknGet', '$tknPut', '$tknFail', '$tknMaxUniformBindingSize', '$tknCreateAttachmentTexture'],
    tknCreateGfxPtr__async: 'auto',
    tknCreateGfxPtr: async (pPlatformContext) => {
        const canvasContext = tknGet(pPlatformContext);
        const gpu = navigator.gpu; // Vulkan: VkInstance, created by the host
        if (!gpu) tknFail('WebGPU is not supported by this browser');

        // Pick a GPU (Vulkan: choose a VkPhysicalDevice)
        const adapter = await gpu.requestAdapter({ powerPreference: 'high-performance' });
        if (adapter === null) tknFail('no WebGPU adapter available');

        // Create the device and its queue (Vulkan: vkCreateDevice + vkGetDeviceQueue)
        const device = await adapter.requestDevice();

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

    // ───────────── Uniform buffer ─────────────
    tknCreateUniformBufferPtr__deps: ['$tknGet', '$tknPut'],
    tknCreateUniformBufferPtr: (pTknGfx, size) => {
        const usage = GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST;
        // Rounded up to 16 bytes as on Vulkan (tknUniformBuffer.c), where tint reads uniforms as whole vec4s
        return tknPut({ buffer: tknGet(pTknGfx).device.createBuffer({ size: Math.ceil(size / 16) * 16, usage }), bindGroups: new Set() });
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
    tknUpdateUniformBufferPtr__deps: ['$tknGet', '$HEAPU8'],
    tknUpdateUniformBufferPtr: (pTknGfx, pUniformBuffer, data, size) => {
        tknGet(pTknGfx).device.queue.writeBuffer(tknGet(pUniformBuffer).buffer, 0, HEAPU8, data, size);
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
    // writeBuffer into a buffer that grows: past its size it is replaced by one at least twice as large. The old one is
    // destroyed after the frame is submitted, so the draws recorded before keep it. writeBuffer needs a multiple of 4 bytes.
    $tknWriteBuffer__deps: ['$HEAPU8'],
    $tknWriteBuffer: (tknGfx, buffer, usage, data, size) => {
        if (size === 0) return buffer;
        const paddedSize = (size + 3) & ~3;
        if (buffer === null || paddedSize > buffer.size) {
            if (buffer !== null) tknGfx.retiredBuffers.push(buffer);
            const capacity = buffer === null ? paddedSize : Math.max(paddedSize, buffer.size * 2);
            buffer = tknGfx.device.createBuffer({ size: capacity, usage: usage | GPUBufferUsage.COPY_DST });
        }
        const bytes = new Uint8Array(paddedSize);
        bytes.set(HEAPU8.subarray(data, data + size));
        tknGfx.device.queue.writeBuffer(buffer, 0, bytes);
        return buffer;
    },

    // indexFormat is a VkIndexType
    tknCreateMeshPtr__deps: ['$tknPut', '$tknIndexFormats', 'tknUpdateMeshPtr'],
    tknCreateMeshPtr: (pTknGfx, vertices, verticesSize, indexFormat, indices, indexCount) => {
        const pMesh = tknPut({ vertexBuffer: null, indexBuffer: null, indexFormat: tknIndexFormats[indexFormat], indexCount: 0 });
        _tknUpdateMeshPtr(pTknGfx, pMesh, vertices, verticesSize, indices, indexCount);
        return pMesh;
    },

    tknDestroyMeshPtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyMeshPtr: (pTknGfx, pMesh) => {
        const mesh = tknGet(pMesh);
        mesh.vertexBuffer?.destroy();
        mesh.indexBuffer?.destroy();
        tknDrop(pMesh);
    },

    tknUpdateMeshPtr__deps: ['$tknGet', '$tknWriteBuffer'],
    tknUpdateMeshPtr: (pTknGfx, pMesh, vertices, verticesSize, indices, indexCount) => {
        const tknGfx = tknGet(pTknGfx);
        const mesh = tknGet(pMesh);
        mesh.vertexBuffer = tknWriteBuffer(tknGfx, mesh.vertexBuffer, GPUBufferUsage.VERTEX, vertices, verticesSize);
        mesh.indexBuffer = tknWriteBuffer(tknGfx, mesh.indexBuffer, GPUBufferUsage.INDEX, indices, indexCount * (mesh.indexFormat === 'uint16' ? 2 : 4));
        mesh.indexCount = indexCount;
    },

    tknCreateInstancePtr__deps: ['$tknPut', 'tknUpdateInstancePtr'],
    tknCreateInstancePtr: (pTknGfx, instances, instancesSize, instanceCount) => {
        const pInstance = tknPut({ buffer: null, instanceCount: 0 });
        _tknUpdateInstancePtr(pTknGfx, pInstance, instances, instancesSize, instanceCount);
        return pInstance;
    },

    tknDestroyInstancePtr__deps: ['$tknGet', '$tknDrop'],
    tknDestroyInstancePtr: (pTknGfx, pInstance) => {
        tknGet(pInstance).buffer?.destroy();
        tknDrop(pInstance);
    },

    tknUpdateInstancePtr__deps: ['$tknGet', '$tknWriteBuffer'],
    tknUpdateInstancePtr: (pTknGfx, pInstance, instances, instancesSize, instanceCount) => {
        const instance = tknGet(pInstance);
        instance.buffer = tknWriteBuffer(tknGet(pTknGfx), instance.buffer, GPUBufferUsage.VERTEX, instances, instancesSize);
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
                    if (binding.unsupported) tknFail(`Binding ${binding.binding} of group ${group} is neither a uniform buffer nor a texture`);
                    let entry = entries.get(binding.binding);
                    if (entry === undefined) {
                        entry = { binding: binding.binding, visibility: 0 };
                        if (binding.buffer) entry.buffer = { type: 'uniform', minBindingSize: 0 };
                        else entry.texture = binding.texture;
                        entries.set(binding.binding, entry);
                    } else if (!entry.buffer !== !binding.buffer) {
                        tknFail(`Binding ${binding.binding} of group ${group} has different types in the shaders`);
                    }
                    entry.visibility |= GPUShaderStage[entryPoint.stage.toUpperCase()];
                    if (binding.buffer) entry.buffer.minBindingSize = Math.max(entry.buffer.minBindingSize, Math.ceil(binding.buffer.size / 16) * 16);
                }
            }
        }
        if (entries.size === 0) tknFail(`No shader uses group ${group}`);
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
                resource: resource.buffer ? { buffer: resource.buffer } : resource.view,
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
                entry.resource = layoutEntry.buffer ? tknGfx.emptyUniformBuffer : tknGfx.emptyAttachments[layoutEntry.texture.sampleType];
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
    tknCreatePipelinePtr__deps: ['$tknGet', '$tknPut', '$tknFail', '$tknVertexFormats', '$tknCullModes', '$tknCompareFunctions', '$UTF8ToString', '$HEAPU32'],
    // Slot 0 is the mesh's vertex buffer, slot 1 the instance buffer
    tknCreatePipelinePtr: (pTknGfx, pShader, vertexEntryPoint, fragmentEntryPoint,
        vertexAttributeCount, instanceAttributeCount, attributeLocations, attributeFormats, attributeOffsets, vertexStride, instanceStride,
        bindGroupLayoutCount, bindGroupLayoutPtrs, colorAttachmentCount, colorAttachmentPtrs, cullMode, pDepthAttachment, depthWriteEnabled, depthCompareFunction) => {
        const device = tknGet(pTknGfx).device;
        const shader = tknGet(pShader);
        const module = shader.module;
        const attributes = (first, count) => {
            const list = [];
            for (let attributeIndex = first; attributeIndex < first + count; attributeIndex++) {
                list.push({
                    shaderLocation: HEAPU32[(attributeLocations >> 2) + attributeIndex],
                    format: tknVertexFormats[HEAPU32[(attributeFormats >> 2) + attributeIndex]],
                    offset: HEAPU32[(attributeOffsets >> 2) + attributeIndex],
                });
            }
            return list;
        };
        const buffers = [
            vertexAttributeCount > 0 ? { arrayStride: vertexStride, stepMode: 'vertex', attributes: attributes(0, vertexAttributeCount) } : null,
            instanceAttributeCount > 0 ? { arrayStride: instanceStride, stepMode: 'instance', attributes: attributes(vertexAttributeCount, instanceAttributeCount) } : null,
        ];
        const bindGroupLayouts = [];
        for (let layoutIndex = 0; layoutIndex < bindGroupLayoutCount; layoutIndex++) {
            bindGroupLayouts.push(tknGet(HEAPU32[(bindGroupLayoutPtrs >> 2) + layoutIndex]).layout);
        }
        const targets = [];
        for (let attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++) {
            targets.push({ format: tknGet(HEAPU32[(colorAttachmentPtrs >> 2) + attachmentIndex]).format });
        }
        const descriptor = {
            layout: device.createPipelineLayout({ bindGroupLayouts }),
            vertex: { module, entryPoint: UTF8ToString(vertexEntryPoint), buffers },
            fragment: { module, entryPoint: UTF8ToString(fragmentEntryPoint), targets },
            primitive: { cullMode: tknCullModes[cullMode] },
        };
        if (pDepthAttachment !== 0) {
            descriptor.depthStencil = {
                format: tknGet(pDepthAttachment).format,
                depthWriteEnabled: depthWriteEnabled !== 0,
                depthCompare: tknCompareFunctions[depthCompareFunction],
            };
        }
        return tknPut(device.createRenderPipeline(descriptor));
    },

    tknDestroyPipelinePtr__deps: ['$tknDrop'],
    tknDestroyPipelinePtr: (pTknGfx, pPipeline) => tknDrop(pPipeline),

    // ───────────── Command recording ─────────────
    tknBeginRenderPassPtr__deps: ['$tknGet', '$tknLoadOps', '$tknStoreOps', '$HEAPU32', '$HEAPF32'],
    tknBeginRenderPassPtr: (pTknGfx, colorAttachmentCount, colorAttachmentPtrs, colorLoadOps, colorStoreOps, clearColors,
        pDepthAttachment, depthLoadOp, depthStoreOp, depthClearValue) => {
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
        if (pDepthAttachment !== 0) {
            descriptor.depthStencilAttachment = {
                view: tknGet(pDepthAttachment).view,
                depthLoadOp: tknLoadOps[depthLoadOp],
                depthStoreOp: tknStoreOps[depthStoreOp],
                depthClearValue,
            };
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
