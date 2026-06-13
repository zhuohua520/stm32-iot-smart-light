const mqtt = require('mqtt');

class MQTTClient {
    /**
     * @param {string} brokerUrl - MQTT broker URL
     * @param {object} db - DeviceDatabase instance
     * @param {object} wss - WebSocketServer instance
     */
    constructor(brokerUrl, db, wss) {
        this.brokerUrl = brokerUrl;
        this.db = db;
        this.wss = wss;
        this.client = null;
        this.connected = false;
        this.reconnectTimer = null;
        this.reconnectDelay = 1000;

        this.connect();
    }

    /**
     * Connect to MQTT broker
     */
    connect() {
        const options = {
            clientId: `iot-server-${Math.random().toString(36).substring(2, 10)}`,
            clean: true,
            reconnectPeriod: 0, // We handle reconnection ourselves
            connectTimeout: 10000,
            keepalive: 60,
        };

        if (process.env.MQTT_USERNAME) {
            options.username = process.env.MQTT_USERNAME;
        }
        if (process.env.MQTT_PASSWORD) {
            options.password = process.env.MQTT_PASSWORD;
        }

        console.log(`[MQTT] Connecting to ${this.brokerUrl}...`);
        this.client = mqtt.connect(this.brokerUrl, options);

        this.client.on('connect', () => {
            console.log('[MQTT] Connected to broker');
            this.connected = true;
            this.reconnectDelay = 1000;
            this.subscribeTopics();
        });

        this.client.on('message', (topic, message) => {
            this.handleMessage(topic, message);
        });

        this.client.on('close', () => {
            console.log('[MQTT] Connection closed');
            this.connected = false;
            this.scheduleReconnect();
        });

        this.client.on('error', (err) => {
            console.error('[MQTT] Error:', err.message);
            this.client.end();
        });

        this.client.on('offline', () => {
            console.log('[MQTT] Going offline');
            this.connected = false;
            this.scheduleReconnect();
        });
    }

    /**
     * Subscribe to device topics
     */
    subscribeTopics() {
        const topics = [
            'device/+/status',
            'device/+/heartbeat',
            'device/+/response',
            'device/+/telemetry',
        ];

        for (const topic of topics) {
            this.client.subscribe(topic, { qos: 1 }, (err) => {
                if (err) {
                    console.error(`[MQTT] Subscribe failed for ${topic}:`, err.message);
                } else {
                    console.log(`[MQTT] Subscribed to ${topic}`);
                }
            });
        }
    }

    /**
     * Schedule reconnection with exponential backoff
     */
    scheduleReconnect() {
        if (this.reconnectTimer) return;

        const delay = this.reconnectDelay;
        console.log(`[MQTT] Reconnecting in ${delay}ms...`);

        this.reconnectTimer = setTimeout(() => {
            this.reconnectTimer = null;
            this.reconnectDelay = Math.min(this.reconnectDelay * 2, 30000);
            this.connect();
        }, delay);
    }

    /**
     * Handle incoming MQTT message
     * @param {string} topic
     * @param {Buffer} message
     */
    handleMessage(topic, message) {
        const msgStr = message.toString();
        let data;

        try {
            data = JSON.parse(msgStr);
        } catch (e) {
            console.warn(`[MQTT] Invalid JSON from ${topic}: ${msgStr.substring(0, 100)}`);
            return;
        }

        const deviceId = data.dId || this.extractDeviceId(topic);
        if (!deviceId) {
            console.warn(`[MQTT] No device ID in message from ${topic}`);
            return;
        }

        // Auto-register device
        this.db.registerDevice(deviceId);

        if (topic.includes('/status')) {
            this.handleStatusReport(deviceId, data);
        } else if (topic.includes('/heartbeat')) {
            this.handleHeartbeat(deviceId, data);
        } else if (topic.includes('/response')) {
            this.handleCommandResponse(deviceId, data);
        } else if (topic.includes('/telemetry')) {
            this.handleTelemetry(deviceId, data);
        }
    }

    /**
     * Extract device ID from topic pattern "device/{id}/..."
     * @param {string} topic
     * @returns {string|null}
     */
    extractDeviceId(topic) {
        const match = topic.match(/^device\/([^/]+)\//);
        return match ? match[1] : null;
    }

    /**
     * Handle device status report
     * @param {string} deviceId
     * @param {object} data
     */
    handleStatusReport(deviceId, data) {
        // Update device status
        this.db.updateDeviceStatus(deviceId, 'online', data.rssi || 0);

        // Update LED states
        if (data.leds && Array.isArray(data.leds)) {
            this.db.batchUpdateLEDs(deviceId, data.leds);
        }

        // Log the event
        this.db.addLog(deviceId, 'status', {
            leds: data.leds,
            rssi: data.rssi,
        });

        // Broadcast to WebSocket clients
        this.wss.broadcast({
            type: 'device_status',
            deviceId,
            data,
            timestamp: data.ts || Math.floor(Date.now() / 1000),
        });
    }

    /**
     * Handle device heartbeat
     * @param {string} deviceId
     * @param {object} data
     */
    handleHeartbeat(deviceId, data) {
        this.db.updateDeviceStatus(deviceId, 'online', data.rssi || 0);
        this.db.addLog(deviceId, 'heartbeat', { rssi: data.rssi });

        this.wss.broadcast({
            type: 'device_heartbeat',
            deviceId,
            timestamp: data.ts || Math.floor(Date.now() / 1000),
        });
    }

    /**
     * Handle command response from device
     * @param {string} deviceId
     * @param {object} data
     */
    handleCommandResponse(deviceId, data) {
        this.db.addLog(deviceId, 'command_response', data);

        this.wss.broadcast({
            type: 'command_response',
            deviceId,
            data,
            timestamp: Math.floor(Date.now() / 1000),
        });
    }

    /**
     * Handle telemetry data (future extension)
     * @param {string} deviceId
     * @param {object} data
     */
    handleTelemetry(deviceId, data) {
        this.db.addLog(deviceId, 'telemetry', data);
    }

    /**
     * Send control command to device
     * @param {string} deviceId
     * @param {object} command - { cmd, params, id }
     * @returns {Promise}
     */
    sendCommand(deviceId, command) {
        return new Promise((resolve, reject) => {
            if (!this.connected) {
                return reject(new Error('MQTT not connected'));
            }

            const topic = `device/${deviceId}/command`;
            const payload = JSON.stringify({
                cmd: command.cmd,
                id: command.id || Date.now(),
                params: command.params || {},
            });

            this.client.publish(topic, payload, { qos: 1 }, (err) => {
                if (err) {
                    console.error(`[MQTT] Failed to publish to ${topic}:`, err.message);
                    return reject(err);
                }
                console.log(`[MQTT] Published to ${topic}: ${payload}`);
                this.db.addLog(deviceId, 'command_sent', command);
                resolve();
            });
        });
    }

    /**
     * Disconnect from MQTT broker
     */
    disconnect() {
        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
            this.reconnectTimer = null;
        }
        if (this.client) {
            this.client.end(true);
            this.client = null;
        }
        this.connected = false;
        console.log('[MQTT] Disconnected');
    }
}

module.exports = MQTTClient;
