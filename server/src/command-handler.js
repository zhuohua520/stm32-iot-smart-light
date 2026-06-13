/**
 * Server-side command handler for processing device commands
 * This maps commands to appropriate actions on the server side
 */
class CommandHandler {
    constructor(db, mqttClient, wss) {
        this.db = db;
        this.mqttClient = mqttClient;
        this.wss = wss;

        // Command handler registry
        this.handlers = {
            'set_led': this.handleSetLed.bind(this),
            'get_status': this.handleGetStatus.bind(this),
            'set_timer': this.handleSetTimer.bind(this),
            'set_scene': this.handleSetScene.bind(this),
        };
    }

    /**
     * Execute a command for a device
     * @param {string} deviceId
     * @param {object} command - { cmd, params, id }
     * @returns {Promise}
     */
    async execute(deviceId, command) {
        const handler = this.handlers[command.cmd];
        if (!handler) {
            throw new Error(`Unknown command: ${command.cmd}`);
        }

        // Pre-execution: log
        this.db.addLog(deviceId, 'command', command);

        // Execute handler
        const result = await handler(deviceId, command);

        // Post-execution: broadcast
        this.wss.broadcast({
            type: 'command_executed',
            deviceId,
            command,
            result,
            timestamp: Math.floor(Date.now() / 1000),
        });

        return result;
    }

    /**
     * Handle set_led command
     * Sends command to device via MQTT
     */
    async handleSetLed(deviceId, command) {
        await this.mqttClient.sendCommand(deviceId, command);
        return { status: 'sent' };
    }

    /**
     * Handle get_status command
     * Sends command to device via MQTT
     */
    async handleGetStatus(deviceId, command) {
        await this.mqttClient.sendCommand(deviceId, command);
        return { status: 'sent' };
    }

    /**
     * Handle set_timer command - server-side scheduled task
     * Future implementation: schedule a task to send command at specified time
     */
    async handleSetTimer(deviceId, command) {
        const { params } = command;
        if (!params || !params.delay_ms) {
            throw new Error('timer requires delay_ms parameter');
        }

        console.log(`[CMD] Scheduling timer for ${deviceId}: ${params.delay_ms}ms`);

        // Schedule the command
        setTimeout(async () => {
            try {
                const timerCommand = {
                    cmd: params.action || 'set_led',
                    id: Date.now(),
                    params: params.action_params || {},
                };
                await this.mqttClient.sendCommand(deviceId, timerCommand);
                this.db.addLog(deviceId, 'timer_executed', timerCommand);
            } catch (err) {
                console.error('[CMD] Timer execution error:', err.message);
            }
        }, params.delay_ms);

        return { status: 'scheduled', delay_ms: params.delay_ms };
    }

    /**
     * Handle set_scene command
     * Future implementation: execute a pre-defined scene (sequence of commands)
     */
    async handleSetScene(deviceId, command) {
        const { params } = command;
        if (!params || !params.scene) {
            throw new Error('scene requires scene name parameter');
        }

        console.log(`[CMD] Executing scene '${params.scene}' for ${deviceId}`);

        // Scene definitions
        const scenes = {
            'all_on': { cmd: 'set_led', params: { led_id: 0, state: 1 } },
            'all_off': { cmd: 'set_led', params: { led_id: 0, state: 0 } },
            'night_mode': { cmd: 'set_led', params: { led_id: 0, state: 1, brightness: 20 } },
        };

        const sceneCmd = scenes[params.scene];
        if (!sceneCmd) {
            throw new Error(`Unknown scene: ${params.scene}`);
        }

        await this.mqttClient.sendCommand(deviceId, {
            cmd: sceneCmd.cmd,
            id: Date.now(),
            params: sceneCmd.params,
        });

        return { status: 'executed', scene: params.scene };
    }
}

module.exports = CommandHandler;
