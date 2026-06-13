require('dotenv').config();
const express = require('express');
const cors = require('cors');
const http = require('http');
const path = require('path');

const DeviceDatabase = require('./database');
const MQTTClient = require('./mqtt-client');
const WebSocketServer = require('./websocket');
const apiRoutes = require('./api-routes');

// ========== Configuration ==========
const PORT = process.env.PORT || 3000;
const DB_PATH = process.env.DB_PATH || path.join(__dirname, '../data/devices.db');
const MQTT_URL = process.env.MQTT_URL || 'mqtt://broker.emqx.io:1883';

// ========== Initialize Database ==========
const db = new DeviceDatabase(DB_PATH);
console.log('[Server] Database initialized');

// ========== Create Express App ==========
const app = express();
app.use(cors());
app.use(express.json());

// Serve static frontend files
app.use(express.static(path.join(__dirname, '../public')));

// ========== Create HTTP Server ==========
const server = http.createServer(app);

// ========== Initialize WebSocket ==========
const wss = new WebSocketServer(server);
console.log('[Server] WebSocket server created');

// ========== Initialize MQTT Client ==========
const mqttClient = new MQTTClient(MQTT_URL, db, wss);
console.log('[Server] MQTT client created');

// ========== Setup API Routes ==========
app.use('/api', apiRoutes(db, mqttClient));

// ========== Error Handler ==========
app.use((err, req, res, next) => {
    console.error('[Server] Error:', err.message);
    res.status(500).json({ error: 'Internal server error' });
});

// ========== Start Server ==========
server.listen(PORT, '0.0.0.0', () => {
    console.log('=============================================');
    console.log(`  STM32 IoT Smart Light Server`);
    console.log(`  Port: ${PORT}`);
    console.log(`  MQTT Broker: ${MQTT_URL}`);
    console.log(`  Database: ${DB_PATH}`);
    console.log(`  Web UI: http://localhost:${PORT}`);
    console.log('=============================================');
});

// ========== Graceful Shutdown ==========
function shutdown() {
    console.log('\n[Server] Shutting down gracefully...');
    mqttClient.disconnect();
    wss.close();
    db.close();
    server.close(() => {
        console.log('[Server] Server closed');
        process.exit(0);
    });
    // Force exit after 5s
    setTimeout(() => process.exit(1), 5000);
}

process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);
process.on('uncaughtException', (err) => {
    console.error('[Server] Uncaught exception:', err);
});
process.on('unhandledRejection', (reason) => {
    console.error('[Server] Unhandled rejection:', reason);
});
