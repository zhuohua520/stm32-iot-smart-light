const { WebSocketServer: WSServer } = require('ws');

class WebSocketServer {
    /**
     * @param {object} server - HTTP server instance
     */
    constructor(server) {
        this.wss = new WSServer({ server, path: '/ws' });
        this.clients = new Set();

        this.wss.on('connection', (ws, req) => {
            console.log(`[WS] Client connected from ${req.socket.remoteAddress}`);
            this.clients.add(ws);

            ws.on('close', () => {
                console.log('[WS] Client disconnected');
                this.clients.delete(ws);
            });

            ws.on('error', (err) => {
                console.error('[WS] Client error:', err.message);
                this.clients.delete(ws);
            });

            ws.on('message', (data) => {
                try {
                    const msg = JSON.parse(data.toString());
                    this.handleMessage(ws, msg);
                } catch (e) {
                    console.warn('[WS] Invalid message:', data.toString().substring(0, 100));
                }
            });

            // Send welcome message
            ws.send(JSON.stringify({
                type: 'connected',
                message: 'STM32 IoT Smart Light Server',
                timestamp: Math.floor(Date.now() / 1000),
            }));
        });

        console.log('[WS] WebSocket server initialized on /ws');
    }

    /**
     * Handle incoming WebSocket message
     * @param {object} ws - WebSocket connection
     * @param {object} msg - Parsed message
     */
    handleMessage(ws, msg) {
        switch (msg.type) {
            case 'ping':
                ws.send(JSON.stringify({ type: 'pong', timestamp: Date.now() }));
                break;
            case 'subscribe_device':
                // Track device subscriptions per client
                ws._deviceSubscriptions = ws._deviceSubscriptions || new Set();
                if (msg.deviceId) {
                    ws._deviceSubscriptions.add(msg.deviceId);
                }
                break;
            case 'unsubscribe_device':
                if (msg.deviceId && ws._deviceSubscriptions) {
                    ws._deviceSubscriptions.delete(msg.deviceId);
                }
                break;
            default:
                console.log('[WS] Unknown message type:', msg.type);
        }
    }

    /**
     * Broadcast message to all connected WebSocket clients
     * @param {object} data - Message data
     * @param {string} [deviceId] - If set, only broadcast to clients subscribed to this device
     */
    broadcast(data, deviceId) {
        const message = JSON.stringify(data);

        for (const client of this.clients) {
            if (client.readyState === 1) { // WebSocket.OPEN
                // If deviceId specified and client has subscriptions, filter
                if (deviceId && client._deviceSubscriptions &&
                    client._deviceSubscriptions.size > 0) {
                    if (!client._deviceSubscriptions.has(deviceId)) {
                        continue;
                    }
                }
                try {
                    client.send(message);
                } catch (err) {
                    console.error('[WS] Send error:', err.message);
                    this.clients.delete(client);
                }
            }
        }
    }

    /**
     * Close all connections
     */
    close() {
        for (const client of this.clients) {
            client.close();
        }
        this.wss.close();
        console.log('[WS] Server closed');
    }
}

module.exports = WebSocketServer;
