const express = require('express');

/**
 * Setup REST API routes
 * @param {object} db - DeviceDatabase instance
 * @param {object} mqttClient - MQTTClient instance
 * @returns {object} Express router
 */
function apiRoutes(db, mqttClient) {
    const router = express.Router();

    // ============ Device Management ============

    /**
     * GET /api/devices - List all devices
     */
    router.get('/devices', (req, res) => {
        try {
            const devices = db.getAllDevices();
            // Parse LED states from concatenated string
            const result = devices.map(dev => {
                const ledStates = db.getLEDStates(dev.id);
                return {
                    ...dev,
                    led_states: ledStates,
                };
            });
            res.json({ success: true, data: result });
        } catch (err) {
            console.error('[API] GET /devices error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    /**
     * GET /api/devices/:id - Get device details
     */
    router.get('/devices/:id', (req, res) => {
        try {
            const device = db.getDevice(req.params.id);
            if (!device) {
                return res.status(404).json({ success: false, error: 'Device not found' });
            }
            device.led_states = db.getLEDStates(req.params.id);
            res.json({ success: true, data: device });
        } catch (err) {
            console.error('[API] GET /devices/:id error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    /**
     * POST /api/devices/register - Register a new device
     */
    router.post('/devices/register', (req, res) => {
        try {
            const { id, name } = req.body;
            if (!id) {
                return res.status(400).json({ success: false, error: 'Device ID required' });
            }
            const device = db.registerDevice(id, name || '');
            res.json({ success: true, data: device });
        } catch (err) {
            console.error('[API] POST /devices/register error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    /**
     * DELETE /api/devices/:id - Delete a device
     */
    router.delete('/devices/:id', (req, res) => {
        try {
            const device = db.getDevice(req.params.id);
            if (!device) {
                return res.status(404).json({ success: false, error: 'Device not found' });
            }
            db.deleteDevice(req.params.id);
            res.json({ success: true, message: 'Device deleted' });
        } catch (err) {
            console.error('[API] DELETE /devices/:id error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    // ============ Device Control ============

    /**
     * POST /api/devices/:id/control - Send control command to device
     * Body: { cmd: "set_led", params: { led_id: 0, state: 1, brightness: 80 } }
     */
    router.post('/devices/:id/control', async (req, res) => {
        try {
            const deviceId = req.params.id;
            const { cmd, params } = req.body;

            if (!cmd) {
                return res.status(400).json({ success: false, error: 'Command (cmd) required' });
            }

            const device = db.getDevice(deviceId);
            if (!device) {
                return res.status(404).json({ success: false, error: 'Device not found' });
            }

            const command = {
                cmd,
                id: Date.now(),
                params: params || {},
            };

            await mqttClient.sendCommand(deviceId, command);
            res.json({
                success: true,
                message: `Command '${cmd}' sent to ${deviceId}`,
                commandId: command.id,
            });
        } catch (err) {
            console.error('[API] POST /devices/:id/control error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    // ============ Device Logs ============

    /**
     * GET /api/devices/:id/logs - Get device logs
     */
    router.get('/devices/:id/logs', (req, res) => {
        try {
            const limit = parseInt(req.query.limit) || 50;
            const logs = db.getLogs(req.params.id, limit);
            res.json({ success: true, data: logs });
        } catch (err) {
            console.error('[API] GET /devices/:id/logs error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    /**
     * GET /api/logs - Get recent logs across all devices
     */
    router.get('/logs', (req, res) => {
        try {
            const limit = parseInt(req.query.limit) || 100;
            const logs = db.getRecentLogs(limit);
            res.json({ success: true, data: logs });
        } catch (err) {
            console.error('[API] GET /logs error:', err.message);
            res.status(500).json({ success: false, error: err.message });
        }
    });

    // ============ Health Check ============

    /**
     * GET /api/health - Server health check
     */
    router.get('/health', (req, res) => {
        res.json({
            success: true,
            data: {
                status: 'healthy',
                uptime: process.uptime(),
                mqtt_connected: mqttClient.connected,
                timestamp: Math.floor(Date.now() / 1000),
            }
        });
    });

    return router;
}

module.exports = apiRoutes;
