// WGSL reflection for the Web implementation of tknGfx, as SPIRV-Reflect is for Vulkan: what a WebGPU layout needs, read
// from the WGSL source. The source is valid WGSL: the build compiles every shader with tint, so nothing is validated here.
//
// tknWgslReflect(code) returns {entryPoints: [{name, stage, inputLocations, bindings}]}, per entry point:
//   stage: 'vertex', 'fragment' or 'compute'
//   inputLocations: the @location of each input, from the parameters and the members of struct parameters
//   bindings: the resources the entry point uses, directly or through the functions it calls, each
//     {group, binding, buffer: {type: 'uniform', size}}: size is the WGSL SizeOf of the variable's type, or
//     {group, binding, texture: {sampleType, viewDimension, multisampled}}, as WebGPU's GPUBindGroupLayoutEntry, or
//     {group, binding, sampler: {type: 'filtering'}}, or
//     {group, binding, unsupported}: a resource of another kind, unsupported naming its address space or type
function tknWgslReflect(code) {
    // ───────────── Tokens ─────────────
    // Every punctuation character is a token of its own: '<' '>' '=' stay apart so that templates such as
    // array<vec4<f32>> close naturally; joined tells that the next token follows with no space, for '<<' and '>>'.
    // Characters are compared by code: only numbers and names with non-ASCII characters are read by a pattern.
    const tokens = [];
    const identifierPattern = /[\p{XID_Start}_][\p{XID_Continue}]*/uy;
    const numberPattern = /0[xX][0-9a-fA-F]*\.?[0-9a-fA-F]*(?:[pP][+-]?[0-9]+)?[fhiu]?|(?:[0-9]+\.?[0-9]*|\.[0-9]+)(?:[eE][+-]?[0-9]+)?[fhiu]?/y;
    // WGSL's blankspace
    const isBlank = (character) => character === 32 || (character >= 9 && character <= 13) || character === 0x85 ||
        character === 0x200e || character === 0x200f || character === 0x2028 || character === 0x2029;
    const isDigit = (character) => character >= 48 && character <= 57;
    const isAsciiNameCharacter = (character) => (character >= 97 && character <= 122) || (character >= 65 && character <= 90) ||
        character === 95 || isDigit(character);
    const identifierEnd = (start) => {
        identifierPattern.lastIndex = start;
        identifierPattern.exec(code);
        return identifierPattern.lastIndex;
    };
    let position = 0;
    while (position < code.length) {
        const character = code.charCodeAt(position);
        const nextCharacter = code.charCodeAt(position + 1); // NaN at the end
        if (isBlank(character)) {
            position++;
        } else if (character === 47 && nextCharacter === 47) { // //
            position = code.indexOf('\n', position);
            if (position < 0) position = code.length;
        } else if (character === 47 && nextCharacter === 42) { // /*, which nests
            let depth = 1;
            position += 2;
            while (depth > 0) {
                const commentCharacter = code.charCodeAt(position);
                const nextCommentCharacter = code.charCodeAt(position + 1);
                if (commentCharacter === 47 && nextCommentCharacter === 42) { depth++; position += 2; }
                else if (commentCharacter === 42 && nextCommentCharacter === 47) { depth--; position += 2; }
                else position++;
            }
        } else {
            const start = position;
            let kind = 'identifier';
            if (isDigit(character) || (character === 46 && isDigit(nextCharacter))) {
                numberPattern.lastIndex = start;
                numberPattern.exec(code);
                position = numberPattern.lastIndex;
                kind = 'number';
            } else if (isAsciiNameCharacter(character)) {
                do position++; while (isAsciiNameCharacter(code.charCodeAt(position)));
                if (code.charCodeAt(position) >= 128) position = identifierEnd(start);
            } else if (character >= 128) { // Outside comments, valid WGSL has non-ASCII characters only in names
                position = identifierEnd(start);
            } else {
                position += character === 45 && nextCharacter === 62 ? 2 : 1; // '->' or one character
                kind = 'punctuation';
            }
            tokens.push({ text: code.slice(start, position), kind, joined: position < code.length && !isBlank(code.charCodeAt(position)) });
        }
    }

    // ───────────── Module-scope declarations ─────────────
    let index = 0;
    const peek = (offset = 0) => tokens[index + offset]?.text;
    const next = () => tokens[index++].text;
    const expect = (text) => {
        if (next() !== text) throw new Error(`tknWgslReflect: expected '${text}' before token ${index - 1}`);
    };
    // Skips a balanced (), [], {} or <> group starting at index
    const skipGroup = () => {
        const open = peek();
        const close = { '(': ')', '[': ']', '{': '}', '<': '>' }[open];
        let depth = 0;
        do {
            const text = next();
            if (text === open) depth++;
            else if (text === close) depth--;
        } while (depth > 0);
    };
    // Up to the ';' that ends the declaration, outside brackets
    const skipStatement = () => {
        while (peek() !== ';') {
            if ('([{'.includes(peek())) skipGroup();
            else index++;
        }
        index++;
    };
    // Each attribute as {name, argument tokens}
    const parseAttributes = () => {
        const attributes = {};
        while (peek() === '@') {
            index++;
            const name = next();
            let start = index;
            let end = index;
            if (peek() === '(') {
                skipGroup();
                start++;
                end = index - 1;
            }
            attributes[name] = tokens.slice(start, end);
        }
        return attributes;
    };
    // A type of list at start: a name with an optional template list, whose arguments are types or expressions kept as
    // token lists. Returns the type and the index after it.
    const typeAt = (list, start) => {
        const type = { name: list[start].text, arguments: [] };
        let position = start + 1;
        if (list[position]?.text === '<') {
            position++;
            while (list[position].text !== '>') {
                const argumentStart = position;
                let depth = 0;
                while (depth > 0 || (list[position].text !== ',' && list[position].text !== '>')) {
                    const text = list[position].text;
                    if ('(['.includes(text) || (text === '<' && list[position - 1].kind === 'identifier')) depth++;
                    else if (')]'.includes(text) || (text === '>' && depth > 0)) depth--;
                    position++;
                }
                type.arguments.push(list.slice(argumentStart, position));
                if (list[position].text === ',') position++;
            }
            position++;
        }
        return [type, position];
    };
    // The tokens of the type at index, which is moved past it
    const takeType = () => {
        const start = index;
        index = typeAt(tokens, index)[1];
        return tokens.slice(start, index);
    };

    const structs = new Map(); // name -> [{attributes, type}]
    const aliases = new Map(); // name -> type tokens
    const constants = new Map(); // name -> {tokens, value}
    const variables = new Map(); // name -> {attributes, addressSpace, type}
    const functions = new Map(); // name -> {attributes, parameters, bodyStart, bodyEnd}
    while (index < tokens.length) {
        const attributes = parseAttributes();
        const keyword = next();
        if (keyword === 'struct') {
            const name = next();
            const members = [];
            expect('{');
            while (peek() !== '}') {
                const memberAttributes = parseAttributes();
                index++; // The member's name
                expect(':');
                members.push({ attributes: memberAttributes, type: takeType() });
                if (peek() === ',') index++;
            }
            index++;
            structs.set(name, members);
        } else if (keyword === 'alias') {
            const name = next();
            expect('=');
            aliases.set(name, takeType());
            expect(';');
        } else if (keyword === 'const' || keyword === 'override') {
            const name = next();
            if (peek() === ':') { index++; takeType(); }
            if (peek() === '=') {
                index++;
                const start = index;
                skipStatement();
                constants.set(name, { tokens: tokens.slice(start, index - 1) });
            } else {
                expect(';');
            }
        } else if (keyword === 'var') {
            let addressSpace = 'handle';
            if (peek() === '<') {
                index++;
                addressSpace = next();
                while (peek() !== '>') index++;
                index++;
            }
            const name = next();
            let type = null;
            if (peek() === ':') {
                index++;
                type = takeType();
            }
            skipStatement();
            variables.set(name, { attributes, addressSpace, type });
        } else if (keyword === 'fn') {
            const name = next();
            const parameters = [];
            expect('(');
            while (peek() !== ')') {
                const parameterAttributes = parseAttributes();
                const parameterName = next();
                expect(':');
                parameters.push({ attributes: parameterAttributes, name: parameterName, type: takeType() });
                if (peek() === ',') index++;
            }
            index++;
            if (peek() === '->') {
                index++;
                parseAttributes();
                takeType();
            }
            parseAttributes(); // Attributes of the body, such as @diagnostic
            const bodyStart = index;
            skipGroup();
            functions.set(name, { attributes, parameters, bodyStart, bodyEnd: index });
        } else {
            index--;
            skipStatement(); // enable, requires, diagnostic, const_assert
        }
    }

    // ───────────── Constant expressions ─────────────
    // Integer expressions: literals, constants, conversions, unary and binary operators by WGSL precedence
    const evaluate = (expressionTokens) => {
        let position = 0;
        const peekText = () => expressionTokens[position]?.text;
        const binary = (operators, operand) => () => {
            let value = operand();
            for (; ;) {
                const operator = operators.find((candidate) => candidate.length === 1
                    ? peekText() === candidate && !(('<>'.includes(candidate)) && expressionTokens[position].joined && expressionTokens[position + 1]?.text === candidate)
                    : peekText() === candidate[0] && expressionTokens[position].joined && expressionTokens[position + 1]?.text === candidate[1]);
                if (!operator) return value;
                position += operator.length;
                const right = operand();
                value = {
                    '*': value * right, '/': Math.trunc(value / right), '%': value % right, '+': value + right, '-': value - right,
                    '<<': value * 2 ** right, '>>': Math.floor(value / 2 ** right), '&': value & right, '^': value ^ right, '|': value | right,
                }[operator];
            }
        };
        const primary = () => {
            const token = expressionTokens[position++];
            if (token.text === '(') {
                const value = bitwise();
                position++;
                return value;
            }
            if (token.text === '-') return -primary();
            if (token.kind === 'number') {
                if (/[.eEpPfh]/.test(token.text.replace(/^0[xX][0-9a-fA-F]*[eE]?/, ''))) throw new Error(`tknWgslReflect: ${token.text} is not an integer`);
                return Number.parseInt(token.text.replace(/[iu]$/, ''));
            }
            if (token.kind === 'identifier' && peekText() === '(') { // i32(), u32()
                position++;
                const value = bitwise();
                position++;
                return value;
            }
            if (constants.has(token.text)) {
                const constant = constants.get(token.text);
                constant.value ??= evaluate(constant.tokens);
                return constant.value;
            }
            throw new Error(`tknWgslReflect: cannot evaluate ${token.text}`);
        };
        const multiplicative = binary(['*', '/', '%'], primary);
        const additive = binary(['+', '-'], multiplicative);
        const shift = binary(['<<', '>>'], additive);
        const bitwise = binary(['&', '^', '|'], shift);
        return bitwise();
    };

    // ───────────── Types ─────────────
    // The type of typeTokens with aliases and predeclared shorthands such as vec3f replaced by what they stand for
    const resolveType = (typeTokens) => {
        const type = typeAt(typeTokens, 0)[0];
        if (aliases.has(type.name)) return resolveType(aliases.get(type.name));
        const shorthand = /^(vec[234]|mat[234]x[234])([fhiu])$/.exec(type.name);
        if (shorthand) type.arguments = [[{ text: { f: 'f32', h: 'f16', i: 'i32', u: 'u32' }[shorthand[2]], kind: 'identifier' }]];
        type.name = shorthand?.[1] ?? type.name;
        return type;
    };
    // WGSL's AlignOf and SizeOf
    const layoutOf = (typeTokens) => {
        const type = resolveType(typeTokens);
        const scalar = { f32: 4, i32: 4, u32: 4, f16: 2 }[type.name];
        if (scalar) return { align: scalar, size: scalar };
        const roundUp = (alignment, value) => Math.ceil(value / alignment) * alignment;
        const vector = /^vec([234])$/.exec(type.name);
        if (vector) {
            const component = layoutOf(type.arguments[0]).size;
            const count = Number(vector[1]);
            return { align: component * (count === 2 ? 2 : 4), size: component * count };
        }
        const matrix = /^mat([234])x([234])$/.exec(type.name);
        if (matrix) {
            const column = layoutOf([{ text: 'vec' + matrix[2], kind: 'identifier' }, { text: '<' }, ...type.arguments[0], { text: '>' }]);
            return { align: column.align, size: Number(matrix[1]) * roundUp(column.align, column.size) };
        }
        if (type.name === 'atomic') return layoutOf(type.arguments[0]);
        if (type.name === 'array') {
            const element = layoutOf(type.arguments[0]);
            return { align: element.align, size: evaluate(type.arguments[1]) * roundUp(element.align, element.size) };
        }
        if (structs.has(type.name)) {
            let align = 0;
            let end = 0;
            for (const member of structs.get(type.name)) {
                const memberLayout = layoutOf(member.type);
                const memberAlign = member.attributes.align ? evaluate(member.attributes.align) : memberLayout.align;
                const memberSize = member.attributes.size ? evaluate(member.attributes.size) : memberLayout.size;
                end = roundUp(memberAlign, end) + memberSize;
                align = Math.max(align, memberAlign);
            }
            return { align, size: roundUp(align, end) };
        }
        throw new Error(`tknWgslReflect: no layout for ${type.name}`);
    };
    const textureTypes = {
        texture_1d: ['1d', false], texture_2d: ['2d', false], texture_2d_array: ['2d-array', false], texture_3d: ['3d', false],
        texture_cube: ['cube', false], texture_cube_array: ['cube-array', false], texture_multisampled_2d: ['2d', true],
        texture_multisampled_2d_array: ['2d-array', true],
        texture_depth_2d: ['2d', false], texture_depth_2d_array: ['2d-array', false], texture_depth_cube: ['cube', false],
        texture_depth_cube_array: ['cube-array', false], texture_depth_multisampled_2d: ['2d', true],
    };
    const describeBinding = (variable) => {
        const binding = { group: evaluate(variable.attributes.group), binding: evaluate(variable.attributes.binding) };
        if (variable.addressSpace === 'uniform') {
            binding.buffer = { type: 'uniform', size: layoutOf(variable.type).size };
            return binding;
        }
        const type = resolveType(variable.type);
        if (variable.addressSpace === 'handle' && type.name === 'sampler') {
            binding.sampler = { type: 'filtering' };
            return binding;
        }
        const texture = textureTypes[type.name];
        if (variable.addressSpace !== 'handle' || !texture) {
            binding.unsupported = variable.addressSpace !== 'handle' ? variable.addressSpace : type.name;
            return binding;
        }
        const sampleType = type.name.startsWith('texture_depth') ? 'depth' : { f32: 'float', i32: 'sint', u32: 'uint' }[type.arguments[0][0].text];
        binding.texture = { sampleType, viewDimension: texture[0], multisampled: texture[1] };
        return binding;
    };

    // ───────────── Static use ─────────────
    // The module-scope variables and functions each function names, leaving out what its declarations shadow
    const keywords = new Set(['let', 'var', 'const']);
    const referencesOf = (fn) => {
        const references = new Set();
        const scopes = [new Set(fn.parameters.map((parameter) => parameter.name))];
        const isLocal = (name) => scopes.some((scope) => scope.has(name));
        let pending = null; // A declared name, in scope after its initializer
        let forScope = false;
        for (let position = fn.bodyStart; position < fn.bodyEnd; position++) {
            const token = tokens[position];
            if (token.text === '{') {
                if (!forScope) scopes.push(new Set()); // A for loop's body shares the scope of the loop's declarations
                forScope = false;
            } else if (token.text === '}') {
                scopes.pop();
            } else if (token.text === 'for') {
                scopes.push(new Set()); // The loop's declarations, in scope in its body
                forScope = true;
            } else if (token.text === ';' && pending) {
                scopes[scopes.length - 1].add(pending);
                pending = null;
            } else if (keywords.has(token.text)) {
                let nameIndex = position + 1;
                if (tokens[nameIndex].text === '<') while (tokens[nameIndex++].text !== '>');
                pending = tokens[nameIndex].text;
                position = nameIndex;
            } else if (token.kind === 'identifier' && tokens[position - 1].text !== '.' && tokens[position - 1].text !== '@' && !isLocal(token.text)) {
                if (variables.has(token.text) || functions.has(token.text)) references.add(token.text);
            }
        }
        return references;
    };
    const functionReferences = new Map(); // Each function's references, read once for every entry point that calls it
    const usedVariables = (name, visited = new Set()) => {
        if (visited.has(name)) return visited;
        visited.add(name);
        if (functions.has(name)) {
            if (!functionReferences.has(name)) functionReferences.set(name, referencesOf(functions.get(name)));
            for (const reference of functionReferences.get(name)) usedVariables(reference, visited);
        }
        return visited;
    };

    // ───────────── Entry points ─────────────
    const stages = ['vertex', 'fragment', 'compute'];
    const entryPoints = [];
    const variableBindings = new Map(); // Each binding, described once for every entry point that uses it
    for (const [name, fn] of functions) {
        const stage = stages.find((candidate) => candidate in fn.attributes);
        if (!stage) continue;
        const inputLocations = [];
        for (const parameter of fn.parameters) {
            if (parameter.attributes.location) {
                inputLocations.push(evaluate(parameter.attributes.location));
                continue;
            }
            const type = resolveType(parameter.type);
            for (const member of structs.get(type.name) ?? []) {
                if (member.attributes.location) inputLocations.push(evaluate(member.attributes.location));
            }
        }
        const bindings = [];
        for (const used of usedVariables(name)) {
            const variable = variables.get(used);
            if (!variable?.attributes.binding) continue;
            if (!variableBindings.has(used)) variableBindings.set(used, describeBinding(variable));
            bindings.push(variableBindings.get(used));
        }
        entryPoints.push({ name, stage, inputLocations, bindings });
    }
    return { entryPoints };
}
