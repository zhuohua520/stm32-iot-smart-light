const Database = require('better-sqlite3');
const path = require('path');
const fs = require('fs');

class DeviceDatabase {
    /**
     * @param {string} dbPath - Path to SQLite database file
     */
    constructor(dbPath) {
        const dir = path.dirname(dbPath);
        if (!fs.existsSync(dir)) {
            fs.mkdirSync(dir, { recursive: true });
        }

        this.db = new Database(dbPath);
        this.db.pragma('journal_mode = WAL');
        this.db.pragma('foreign_keys = ON');
        this.initializeSchema();
        console.log(`[DB] Database opened: ${dbPath}`);
    }

    /**
     * Initialize database schema from schema.sql
     */
    initializeSchema() {
        const schemaPath = path.join(__dirname, '../database/schema.sql');
        const schema = fs.readFileSync(schemaPath, 'utf8');
        this.db.exec(schema);
        console.log('[DB] Schema initialized');
    }

    // ==================== Device Operations ====================

    /**
     * Register a new device or return existing one
     * @param {string} id
     * @param {string} name
     * @returns {object}
     */
    registerDevice(id, name = '') {
        const existing = this.getDevice(id);
        if (existing) return existing;

        const stmt = this.db.prepare(
            'INSERT INTO devices (id, name, status) VALUES (?, ?, ?)'
        );
        stmt.run(id, name, 'offline');
        this.addLog(id, 'registered', { name });
        return this.getDevice(id);
    }

    /**
     * Get device by ID
     * @param {string} id
     * @returns {object|undefined}
     */
    getDevice(id) {
        return this.db.prepare('SELECT * FROM devices WHERE id = ?').get(id);
    }

    /**
     * Get all devices
     * @returns {object[]}
     */
    getAllDevices() {
        return this.db.prepare(
            'SELECT d.*, GROUP_CONCAT(ls.led_index || ":" || ls.state || ":" || ls.brightness) as led_states ' +
            'FROM devices d ' +
            'LEFT JOIN led_states ls ON ls.device_id = d.id ' +
            'GROUP BY d.id ' +
            'ORDER BY d.updated_at DESC'
        ).all();
    }

    /**
     * Update device online status
     * @param {string} id
     * @param {string} status
     * @param {number} rssi
     */
    updateDeviceStatus(id, status, rssi = 0) {
        const now = Math.floor(Date.now() / 1000);
        this.db.prepare(
            'UPDATE devices SET status = ?, wifi_rssi = ?, last_online = ?, updated_at = ? WHERE id = ?'
        ).run(status, rssi, now, now, id);
    }

    /**
     * Delete a device and all its related data
     * @param {string} id
     */
    deleteDevice(id) {
        const delLogs = this.db.prepare('DELETE FROM device_logs WHERE device_id = ?');
        const delLEDs = this.db.prepare('DELETE FROM led_states WHERE device_id = ?');
        const delDevice = this.db.prepare('DELETE FROM devices WHERE id = ?');

        const transaction = this.db.transaction(() => {
            delLogs.run(id);
            delLEDs.run(id);
            delDevice.run(id);
        });
        transaction();
    }

    // ==================== LED State Operations ====================

    /**
     * Update LED state for a device
     * @param {string} deviceId
     * @param {number} ledIndex
     * @param {number} state
     * @param {number} brightness
     */
    updateLEDState(deviceId, ledIndex, state, brightness = 0) {
        const now = Math.floor(Date.now() / 1000);
        this.db.prepare(`
            INSERT INTO led_states (device_id, led_index, state, brightness, updated_at)
            VALUES (?, ?, ?, ?, ?)
            ON CONFLICT(device_id, led_index) DO UPDATE SET
                state = excluded.state,
                brightness = excluded.brightness,
                updated_at = excluded.updated_at
        `).run(deviceId, ledIndex, state, brightness, now);
    }

    /**
     * Get LED states for a device
     * @param {string} deviceId
     * @returns {object[]}
     */
    getLEDStates(deviceId) {
        return this.db.prepare(
            'SELECT led_index, state, brightness FROM led_states WHERE device_id = ? ORDER BY led_index'
        ).all(deviceId);
    }

    /**
     * Batch update all LED states from a status report
     * @param {string} deviceId
     * @param {object[]} leds
     */
    batchUpdateLEDs(deviceId, leds) {
        const update = this.db.prepare(`
            INSERT INTO led_states (device_id, led_index, state, brightness, updated_at)
            VALUES (?, ?, ?, ?, ?)
            ON CONFLICT(device_id, led_index) DO UPDATE SET
                state = excluded.state,
                brightness = excluded.brightness,
                updated_at = excluded.updated_at
        `);

        const transaction = this.db.transaction((leds) => {
            const now = Math.floor(Date.now() / 1000);
            for (const led of leds) {
                update.run(deviceId, led.id, led.state, led.brightness || 0, now);
            }
        });

        transaction(leds);
    }

    // ==================== Log Operations ====================

    /**
     * Add an event log entry
     * @param {string} deviceId
     * @param {string} eventType
     * @param {object} payload
     */
    addLog(deviceId, eventType, payload = {}) {
        const now = Math.floor(Date.now() / 1000);
        this.db.prepare(
            'INSERT INTO device_logs (device_id, event_type, payload, timestamp) VALUES (?, ?, ?, ?)'
        ).run(deviceId, eventType, JSON.stringify(payload), now);
    }

    /**
     * Get logs for a device
     * @param {string} deviceId
     * @param {number} limit
     * @returns {object[]}
     */
    getLogs(deviceId, limit = 50) {
        return this.db.prepare(
            'SELECT * FROM device_logs WHERE device_id = ? ORDER BY timestamp DESC LIMIT ?'
        ).all(deviceId, limit);
    }

    /**
     * Get recent logs across all devices
     * @param {number} limit
     * @returns {object[]}
     */
    getRecentLogs(limit = 100) {
        return this.db.prepare(
            'SELECT * FROM device_logs ORDER BY timestamp DESC LIMIT ?'
        ).all(limit);
    }

    // ==================== Lifecycle ====================

    close() {
        this.db.close();
        console.log('[DB] Database closed');
    }
}

module.exports = DeviceDatabase;
