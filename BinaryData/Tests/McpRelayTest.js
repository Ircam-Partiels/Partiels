'use strict';

// Checks the Claude extension of Partiels (MCP Bundle) and that its MCP relay behaves the same way
// as the MCP host of Partiels (Partiels --mcp-host).
//
// The extension is created with Partiels --mcpb and extracted, its manifest and its offline
// responses are checked, then each client is connected to a fake MCP server of Partiels that uses
// the protocol of juce::InterprocessConnection, the same scenario is played with both clients (with
// and without the server), and the outputs of the clients and the messages received by the server
// are compared. The relay is loaded with a dynamic import like the Node.js host of Claude.
//
// Usage: node McpRelayTest.js <partiels-executable> <output-directory>

const assert = require('assert');
const fs = require('fs');
const net = require('net');
const path = require('path');
const zlib = require('zlib');
const { spawn, execFileSync } = require('child_process');

const [partielsExecutable, outputDirectory] = process.argv.slice(2);
if (partielsExecutable === undefined || outputDirectory === undefined) {
    console.error('Usage: node McpRelayTest.js <partiels-executable> <output-directory>');
    process.exit(2);
}

const timeoutMs = 10000;
const magicMessageHeader = 0xf2b49e2c;

// The protocol of juce::InterprocessConnection (implemented independently of the relay)
function encodeMessage(text) {
    const payload = Buffer.from(text, 'utf8');
    const header = Buffer.alloc(8);
    header.writeUInt32LE(magicMessageHeader, 0);
    header.writeUInt32LE(payload.length, 4);
    return Buffer.concat([header, payload]);
}

function createDecoder(onMessage) {
    let buffer = Buffer.alloc(0);
    return (data) => {
        buffer = Buffer.concat([buffer, data]);
        while (buffer.length >= 8) {
            assert.strictEqual(buffer.readUInt32LE(0), magicMessageHeader, 'Invalid message header');
            const size = buffer.readUInt32LE(4);
            if (buffer.length < 8 + size) {
                break;
            }
            onMessage(buffer.subarray(8, 8 + size).toString('utf8'));
            buffer = buffer.subarray(8 + size);
        }
    };
}

// Extracts the entries of a ZIP file (the local headers written by juce::ZipFile::Builder contain the sizes)
function extractZip(file, directory) {
    const data = fs.readFileSync(file);
    const entries = [];
    let offset = 0;
    while (offset + 30 <= data.length && data.readUInt32LE(offset) === 0x04034b50) {
        const method = data.readUInt16LE(offset + 8);
        const compressedSize = data.readUInt32LE(offset + 18);
        const nameLength = data.readUInt16LE(offset + 26);
        const extraLength = data.readUInt16LE(offset + 28);
        const name = data.toString('utf8', offset + 30, offset + 30 + nameLength);
        const start = offset + 30 + nameLength + extraLength;
        const content = data.subarray(start, start + compressedSize);
        assert.ok(method === 0 || method === 8, 'Unsupported compression method for ' + name);
        const target = path.join(directory, name);
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, method === 8 ? zlib.inflateRawSync(content) : content);
        entries.push(name);
        offset = start + compressedSize;
    }
    return entries;
}

// A fake MCP server of Partiels:
// - echo: answers with the parameters of the request
// - drop: closes the connection without answering
class FakeServer {
    constructor() {
        this.received = [];
        this.sockets = new Set();
        this.server = net.createServer((socket) => {
            this.sockets.add(socket);
            socket.on('close', () => this.sockets.delete(socket));
            socket.on('error', () => {});
            socket.on('data', createDecoder((text) => {
                const message = JSON.parse(text);
                this.received.push(message);
                if (message.method === 'echo') {
                    socket.write(encodeMessage(JSON.stringify({ jsonrpc: '2.0', id: message.id, result: message.params ?? {} })));
                } else if (message.method === 'drop') {
                    socket.destroy();
                }
            }));
        });
    }

    listen() {
        return new Promise((resolve) => this.server.listen(0, '127.0.0.1', () => resolve(this.server.address().port)));
    }

    // Stops accepting the connections (the established connections are kept)
    // and returns a promise resolved once all the connections are closed
    close() {
        return new Promise((resolve) => this.server.close(() => resolve()));
    }
}

class Client {
    constructor(command, args) {
        this.outputs = [];
        this.waiters = [];
        this.buffer = '';
        // Partiels is never launched by the clients during the tests
        this.process = spawn(command, args, { stdio: ['pipe', 'pipe', 'ignore'], env: { ...process.env, PARTIELS_MCP_NO_LAUNCH: '1' } });
        this.exit = new Promise((resolve) => this.process.on('exit', (code) => resolve(code)));
        this.process.stdout.setEncoding('utf8');
        this.process.stdout.on('data', (data) => {
            this.buffer += data;
            let index;
            while ((index = this.buffer.indexOf('\n')) >= 0) {
                const line = this.buffer.slice(0, index);
                this.buffer = this.buffer.slice(index + 1);
                // The standard output is reserved to the MCP messages
                this.outputs.push(JSON.parse(line));
            }
            this.notify();
        });
    }

    notify() {
        this.waiters = this.waiters.filter((waiter) => !waiter());
    }

    send(message) {
        this.process.stdin.write((typeof message === 'string' ? message : JSON.stringify(message)) + '\n');
    }

    // Sends a message and waits until the client has written count messages
    sendAndWait(message, count) {
        this.send(message);
        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => reject(new Error('Timeout while waiting for ' + count + ' outputs (got ' + JSON.stringify(this.outputs) + ')')), timeoutMs);
            this.waiters.push(() => {
                if (this.outputs.length >= count) {
                    clearTimeout(timer);
                    resolve();
                    return true;
                }
                return false;
            });
            this.notify();
        });
    }
}

async function runScenario(name, command, args) {
    const server = new FakeServer();
    const port = await server.listen();
    const client = new Client(command, [...args, String(port)]);
    const request = (id, method, params) => ({ jsonrpc: '2.0', id: id, method: method, ...(params !== undefined && { params: params }) });

    // With the server
    // A request is relayed and its response is written (with non-ASCII characters)
    await client.sendAndWait(request(1, 'echo', { text: 'Héllo ✓' }), 1);
    // A notification is relayed without response and the empty lines are ignored
    client.send({ jsonrpc: '2.0', method: 'notifications/initialized' });
    client.send('');
    // An invalid message generates a parse error
    await client.sendAndWait('{invalid', 2);
    // The pending requests are answered with an error when the connection is lost
    await client.sendAndWait(request('lost', 'drop'), 3);
    // The client reconnects to the server
    await client.sendAndWait(request(2, 'echo', { value: 42 }), 4);

    // Without the server
    // The server stops accepting connections, then the connection is closed by the server and the client waits for
    // the error of the pending request, so the client knows that the connection is lost before the next messages
    const closed = server.close();
    await client.sendAndWait(request('closed', 'drop'), 5);
    await closed;
    // The notifications are ignored
    client.send({ jsonrpc: '2.0', method: 'notifications/initialized' });
    // The static methods are answered with the offline responses
    await client.sendAndWait(request(3, 'initialize', { protocolVersion: '2025-06-18', capabilities: {} }), 6);
    await client.sendAndWait(request(4, 'initialize', { protocolVersion: '1999-01-01' }), 7);
    await client.sendAndWait(request(5, 'tools/list'), 8);
    await client.sendAndWait(request(6, 'resources/list'), 9);
    await client.sendAndWait(request(7, 'ping'), 10);
    // The tool calls are answered with a tool error
    await client.sendAndWait(request(8, 'tools/call', { name: 'get_document_state', arguments: {} }), 11);
    // The other methods are answered with an error
    await client.sendAndWait(request(9, 'prompts/list'), 12);

    // The client quits with the shutdown method
    client.send({ jsonrpc: '2.0', method: 'shutdown' });
    let timer;
    const code = await Promise.race([client.exit, new Promise((resolve) => (timer = setTimeout(() => resolve('timeout'), timeoutMs)))]);
    clearTimeout(timer);
    if (code === 'timeout') {
        client.process.kill();
    }

    // The message of the parse error depends on the JSON parser
    const outputs = client.outputs.map((output) => {
        if (output.error && output.error.code === -32700) {
            assert.ok(output.error.message.startsWith('Parse error: '), name + ': unexpected parse error message');
            return { ...output, error: { code: output.error.code } };
        }
        return output;
    });
    return { code: code, outputs: outputs, received: server.received };
}

async function main() {
    // Creates and extracts the extension
    const extensionFile = path.join(outputDirectory, 'Partiels.mcpb');
    const extensionDirectory = path.join(outputDirectory, 'Partiels.mcpb.content');
    fs.rmSync(extensionDirectory, { recursive: true, force: true });
    fs.mkdirSync(outputDirectory, { recursive: true });
    execFileSync(partielsExecutable, ['--mcpb', '--output=' + extensionFile], { stdio: 'ignore' });
    const entries = extractZip(extensionFile, extensionDirectory);
    assert.deepStrictEqual(entries.sort(), ['icon.png', 'manifest.json', 'server/McpRelay.js', 'server/offline.json'], 'Unexpected entries of the extension');

    // Checks the manifest and the offline responses
    const manifest = JSON.parse(fs.readFileSync(path.join(extensionDirectory, 'manifest.json'), 'utf8'));
    const offline = JSON.parse(fs.readFileSync(path.join(extensionDirectory, 'server', 'offline.json'), 'utf8'));
    assert.strictEqual(manifest.server.type, 'node');
    assert.ok(fs.existsSync(path.join(extensionDirectory, manifest.server.entry_point)), 'The entry point of the extension is missing');
    assert.ok(fs.existsSync(path.join(extensionDirectory, manifest.icon)), 'The icon of the extension is missing');
    const tools = offline.results['tools/list'].tools;
    assert.ok(tools.length > 0, 'The offline responses contain no tool');
    assert.deepStrictEqual(manifest.tools.map((tool) => tool.name), tools.map((tool) => tool.name), 'The tools of the manifest differ from the offline tools');

    // Claude imports the entry point from its own Node.js host script, with the arguments in process.argv
    const relayScript = path.join(extensionDirectory, manifest.server.entry_point);
    const loaderScript = path.join(outputDirectory, 'McpRelayLoader.mjs');
    fs.writeFileSync(loaderScript, [
        "import { pathToFileURL } from 'url';",
        'const [entry, ...args] = process.argv.slice(2);',
        'process.argv = [process.argv[0], entry, ...args];',
        'await import(pathToFileURL(entry).toString());',
    ].join('\n'));

    const host = await runScenario('Host', partielsExecutable, ['--mcp-host']);
    const relay = await runScenario('Relay', process.execPath, [loaderScript, relayScript]);
    console.log('Host outputs: ' + JSON.stringify(host.outputs).slice(0, 2000));
    console.log('Relay outputs: ' + JSON.stringify(relay.outputs).slice(0, 2000));

    const notRunning = 'Partiels is not running or its MCP server is not enabled.';
    const initialize = (version) => ({ ...offline.results.initialize, protocolVersion: version });
    const expectedOutputs = [
        { jsonrpc: '2.0', id: 1, result: { text: 'Héllo ✓' } },
        { jsonrpc: '2.0', id: null, error: { code: -32700 } },
        { jsonrpc: '2.0', id: 'lost', error: { code: -32603, message: 'The connection to Partiels has been lost.' } },
        { jsonrpc: '2.0', id: 2, result: { value: 42 } },
        { jsonrpc: '2.0', id: 'closed', error: { code: -32603, message: 'The connection to Partiels has been lost.' } },
        { jsonrpc: '2.0', id: 3, result: initialize('2025-06-18') },
        { jsonrpc: '2.0', id: 4, result: initialize(offline.protocolVersions[0]) },
        { jsonrpc: '2.0', id: 5, result: offline.results['tools/list'] },
        { jsonrpc: '2.0', id: 6, result: offline.results['resources/list'] },
        { jsonrpc: '2.0', id: 7, result: {} },
        { jsonrpc: '2.0', id: 8, result: offline.toolCallResult },
        { jsonrpc: '2.0', id: 9, error: { code: -32603, message: notRunning } },
    ];
    const expectedReceived = [
        { jsonrpc: '2.0', id: 1, method: 'echo', params: { text: 'Héllo ✓' } },
        { jsonrpc: '2.0', method: 'notifications/initialized' },
        { jsonrpc: '2.0', id: 'lost', method: 'drop' },
        { jsonrpc: '2.0', id: 2, method: 'echo', params: { value: 42 } },
        { jsonrpc: '2.0', id: 'closed', method: 'drop' },
    ];
    assert.strictEqual(offline.toolCallResult.isError, true, 'The offline tool calls must return an error');
    for (const [name, result] of [['Host', host], ['Relay', relay]]) {
        assert.strictEqual(result.code, 0, name + ': unexpected exit code');
        assert.deepStrictEqual(result.outputs, expectedOutputs, name + ': unexpected outputs');
        assert.deepStrictEqual(result.received, expectedReceived, name + ': unexpected received messages');
    }
    console.log('The Claude extension is valid and its MCP relay behaves like the MCP host');
}

main().catch((error) => {
    console.error(error);
    process.exit(1);
});
