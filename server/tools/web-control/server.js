/**
 * Web + TCP Control Server for STM32 IoT Smart Light
 *
 * Listens for TCP connections from the STM32 (via ESP8266 AT+CIPSTART),
 * and serves a web UI on HTTP for controlling LEDs.
 *
 * Protocol (newline-delimited ASCII over TCP, port 12345):
 *   -> LED:<id>:<state>    Set single LED (0=Red, 1=Green)
 *   -> LED_ALL:<state>     Set all LEDs
 *   -> PING                Keep-alive
 *   <- OK                  Success
 *   <- ERR:<msg>           Failure
 *   <- PONG                PING response
 *
 * Usage:
 *   node server.js
 *   Open http://localhost:3001
 */

const express = require('express');
const net = require('net');
const path = require('path');

// ======================== Configuration ========================

const TCP_PORT = 12345;
const WEB_PORT = 3001;
const CMD_TIMEOUT = 5000; // ms to wait for response from device

// ======================== TCP Server (device connection) ========================

let deviceSocket = null;
let responseBuffer = '';
let ledStates = [0, 0]; // Red, Green

const tcpServer = net.createServer((socket) => {
    const remoteAddr = socket.remoteAddress || 'unknown';
    console.log('[TCP] Device connected from', remoteAddr);

    // If a previous connection exists, close it
    if (deviceSocket && deviceSocket !== socket) {
        console.log('[TCP] Closing previous connection');
        deviceSocket.destroy();
    }
    deviceSocket = socket;
    responseBuffer = '';

    socket.on('data', (data) => {
        const text = data.toString();
        console.log('[TCP] Received:', JSON.stringify(text));
        responseBuffer += text;

        // Process complete newline-delimited responses
        let newlineIdx;
        while ((newlineIdx = responseBuffer.indexOf('\n')) !== -1) {
            const line = responseBuffer.substring(0, newlineIdx).replace(/\r$/, '');
            responseBuffer = responseBuffer.substring(newlineIdx + 1);

            if (line === 'OK') {
                console.log('[TCP] Response: OK');
                if (pendingResolve) {
                    pendingResolve(true);
                    clearPending();
                }
            } else if (line.startsWith('ERR:')) {
                var msg = line.substring(4);
                console.log('[TCP] Response: ERR:', msg);
                if (pendingReject) {
                    pendingReject(new Error(msg));
                    clearPending();
                }
            } else if (line === 'PONG') {
                // Received PONG in response to our PING (server-initiated ping)
                console.log('[TCP] Response: PONG');
                if (pendingResolve) {
                    pendingResolve(true);
                    clearPending();
                }
            } else if (line === 'PING') {
                // Device keepalive, respond with PONG
                console.log('[TCP] Keepalive from device');
                deviceSocket.write('PONG\n');
            } else if (line.length > 0) {
                console.log('[TCP] Unknown response:', line);
            }
        }
    });

    socket.on('close', () => {
        console.log('[TCP] Device disconnected');
        deviceSocket = null;
        if (pendingReject) {
            pendingReject(new Error('Device disconnected'));
            clearPending();
        }
    });

    socket.on('error', (err) => {
        console.error('[TCP] Socket error:', err.message);
        deviceSocket = null;
        if (pendingReject) {
            pendingReject(new Error(err.message));
            clearPending();
        }
    });
});

tcpServer.listen(TCP_PORT, '0.0.0.0', () => {
    console.log('[TCP] Server listening on port', TCP_PORT);
});

tcpServer.on('error', (err) => {
    console.error('[TCP] Server error:', err.message);
});

// ======================== Command Queue ========================

let cmdQueue = [];
let cmdInProgress = false;
let pendingResolve = null;
let pendingReject = null;
let pendingTimer = null;

function sendCommand(cmd) {
    return new Promise((resolve, reject) => {
        if (!deviceSocket) {
            return reject(new Error('Device not connected'));
        }
        cmdQueue.push({ cmd: cmd, resolve: resolve, reject: reject });
        processQueue();
    });
}

function processQueue() {
    if (cmdInProgress || cmdQueue.length === 0) return;
    cmdInProgress = true;
    const item = cmdQueue.shift();

    pendingResolve = item.resolve;
    pendingReject = item.reject;
    pendingTimer = setTimeout(function () {
        if (pendingReject) {
            var rejectFn = pendingReject;
            clearPending();
            rejectFn(new Error('Response timeout (' + CMD_TIMEOUT + 'ms)'));
        }
    }, CMD_TIMEOUT);

    console.log('[TCP] Sending:', JSON.stringify(item.cmd));
    deviceSocket.write(item.cmd + '\n');
}

function clearPending() {
    cmdInProgress = false;
    if (pendingTimer) {
        clearTimeout(pendingTimer);
        pendingTimer = null;
    }
    pendingResolve = null;
    pendingReject = null;
    // Process next in queue
    processQueue();
}

// ======================== Express Web Server ========================

const app = express();
app.use(express.json());
app.use(express.static(path.join(__dirname, 'public')));

// Status
app.get('/api/status', function (req, res) {
    res.json({
        serverAlive: true,
        deviceConnected: deviceSocket !== null,
        ledStates: ledStates,
        mode: 'tcp_direct',
        timestamp: Date.now()
    });
});

// Set all LEDs — MUST be defined BEFORE single-LED route
app.post('/api/led/all/:state', async function (req, res) {
    try {
        const state = parseInt(req.params.state);
        if (state !== 0 && state !== 1) {
            return res.status(400).json({ error: 'State must be 0 or 1' });
        }

        await sendCommand('LED_ALL:' + state);
        ledStates = [state, state];
        res.json({
            success: true,
            state: state,
            message: 'All LEDs ' + (state ? 'ON' : 'OFF')
        });
    } catch (err) {
        res.status(503).json({ error: err.message });
    }
});

// Set single LED
app.post('/api/led/:id/:state', async function (req, res) {
    try {
        const id = parseInt(req.params.id);
        const state = parseInt(req.params.state);
        if (id < 0 || id > 1) {
            return res.status(400).json({ error: 'LED ID must be 0 or 1' });
        }
        if (state !== 0 && state !== 1) {
            return res.status(400).json({ error: 'State must be 0 or 1' });
        }

        await sendCommand('LED:' + id + ':' + state);
        ledStates[id] = state;
        const names = ['Red', 'Green'];
        res.json({
            success: true,
            led: id,
            state: state,
            message: names[id] + ' ' + (state ? 'ON' : 'OFF')
        });
    } catch (err) {
        res.status(503).json({ error: err.message });
    }
});

// ======================== Start ========================

app.listen(WEB_PORT, '0.0.0.0', function () {
    console.log('');
    console.log('============================================');
    console.log('  STM32 IoT Smart Light - Web + TCP Control');
    console.log('  Web UI: http://localhost:' + WEB_PORT);
    console.log('  TCP:    port ' + TCP_PORT + ' (device connection)');
    console.log('  Mode:   Direct TCP (no cloud)');
    console.log('============================================');
    console.log('');
});
