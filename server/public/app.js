/**
 * STM32 IoT Smart Light - Frontend Application
 * Handles device list, real-time updates via WebSocket, and LED control
 */

// ===== State =====
let state = {
    devices: [],
    selectedDeviceId: null,
    ws: null,
    wsReconnectTimer: null,
};

// ===== DOM References =====
const $ = (id) => document.getElementById(id);
const deviceList = $('deviceList');
const deviceDetail = $('deviceDetail');
const noSelection = $('noSelection');
const ledGrid = $('ledGrid');
const logList = $('logList');
const connDot = $('connDot');
const connText = $('connText');

// ===== WebSocket Connection =====
function connectWebSocket() {
    const protocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
    const wsUrl = `${protocol}//${location.host}/ws`;

    if (state.ws) {
        state.ws.close();
    }

    state.ws = new WebSocket(wsUrl);

    state.ws.onopen = () => {
        console.log('[WS] Connected');
        connDot.className = 'dot online';
        connText.textContent = '已连接';
        state.wsReconnectTimer = null;
    };

    state.ws.onclose = () => {
        console.log('[WS] Disconnected');
        connDot.className = 'dot offline';
        connText.textContent = '已断开';
        scheduleReconnect();
    };

    state.ws.onerror = (err) => {
        console.error('[WS] Error:', err);
        connDot.className = 'dot offline';
        connText.textContent = '连接错误';
    };

    state.ws.onmessage = (event) => {
        try {
            const msg = JSON.parse(event.data);
            handleWSMessage(msg);
        } catch (e) {
            console.warn('[WS] Invalid message:', event.data);
        }
    };
}

function scheduleReconnect() {
    if (state.wsReconnectTimer) return;
    state.wsReconnectTimer = setTimeout(() => {
        state.wsReconnectTimer = null;
        connDot.className = 'dot connecting';
        connText.textContent = '重连中...';
        connectWebSocket();
    }, 3000);
}

function handleWSMessage(msg) {
    switch (msg.type) {
        case 'connected':
            console.log('[WS] Server:', msg.message);
            refreshDevices();
            break;

        case 'device_status':
            updateDeviceState(msg.deviceId, msg.data);
            break;

        case 'device_heartbeat':
            updateDeviceHeartbeat(msg.deviceId);
            break;

        case 'command_response':
            console.log('[WS] Command response:', msg.deviceId, msg.data);
            break;

        case 'device_online':
        case 'device_offline':
            refreshDevices();
            break;
    }
}

// ===== API Calls =====
async function apiFetch(url, options = {}) {
    try {
        const resp = await fetch(url, {
            headers: { 'Content-Type': 'application/json' },
            ...options,
        });
        const data = await resp.json();
        return data;
    } catch (err) {
        console.error(`[API] ${url}:`, err);
        return { success: false, error: err.message };
    }
}

async function refreshDevices() {
    const result = await apiFetch('/api/devices');
    if (result.success) {
        state.devices = result.data;
        renderDeviceList();
        if (state.selectedDeviceId) {
            renderDeviceDetail(state.selectedDeviceId);
        }
    }
}

async function sendCommand(deviceId, cmd, params = {}) {
    const result = await apiFetch(`/api/devices/${deviceId}/control`, {
        method: 'POST',
        body: JSON.stringify({ cmd, params }),
    });
    return result;
}

async function loadLogs(deviceId) {
    const result = await apiFetch(`/api/devices/${deviceId}/logs?limit=20`);
    if (result.success) {
        renderLogs(result.data);
    }
}

// ===== Rendering =====
function renderDeviceList() {
    if (state.devices.length === 0) {
        deviceList.innerHTML = '<div class="no-devices">暂无设备</div>';
        return;
    }

    deviceList.innerHTML = state.devices.map(dev => `
        <div class="device-card ${state.selectedDeviceId === dev.id ? 'active' : ''}"
             onclick="selectDevice('${dev.id}')">
            <div class="device-name">
                <span>${dev.name || dev.id}</span>
                <span class="status-dot ${dev.status === 'online' ? 'online' : 'offline'}"></span>
            </div>
            <div class="device-id">${dev.id}</div>
            <div class="device-status">
                ${dev.status === 'online' ? '🟢 在线' : '⚫ 离线'}
                ${dev.wifi_rssi ? ` | RSSI: ${dev.wifi_rssi}dBm` : ''}
            </div>
        </div>
    `).join('');
}

function selectDevice(deviceId) {
    state.selectedDeviceId = deviceId;
    renderDeviceList();
    renderDeviceDetail(deviceId);
    loadLogs(deviceId);
}

function renderDeviceDetail(deviceId) {
    const dev = state.devices.find(d => d.id === deviceId);
    if (!dev) {
        deviceDetail.classList.add('hidden');
        noSelection.classList.remove('hidden');
        return;
    }

    deviceDetail.classList.remove('hidden');
    noSelection.classList.add('hidden');

    // Header
    $('detailTitle').textContent = dev.name || dev.id;
    $('detailStatus').textContent = dev.status === 'online' ? '在线' : '离线';
    $('detailStatus').className = 'device-badge ' + dev.status;

    // Info
    $('detailId').textContent = dev.id;
    $('detailRssi').textContent = dev.wifi_rssi ? `${dev.wifi_rssi} dBm` : '-';
    $('detailLastSeen').textContent = dev.last_online
        ? new Date(dev.last_online * 1000).toLocaleString()
        : '-';
    $('detailMqtt').textContent = dev.status === 'online' ? '已连接' : '未连接';

    // LED controls
    renderLEDControls(deviceId, dev.led_states || []);
}

function renderLEDControls(deviceId, ledStates) {
    const ledNames = ['红灯 (LED_R)', '绿灯 (LED_G)', '蓝灯 (LED_BLUE)'];
    const ledIcons = ['🔴', '🟢', '🔵'];

    ledGrid.innerHTML = ledNames.map((name, i) => {
        const led = ledStates.find(s => s.led_index === i);
        const state_on = led ? led.state === 1 : false;

        return `
            <div class="led-card">
                <div class="led-icon ${state_on ? 'on' : ''}">${ledIcons[i] || '💡'}</div>
                <div class="led-name">${name}</div>
                <button class="led-toggle ${state_on ? 'on' : 'off'}"
                        onclick="toggleLed('${deviceId}', ${i}, ${state_on ? 0 : 1})">
                    ${state_on ? '关灯' : '开灯'}
                </button>
            </div>
        `;
    }).join('');
}

function renderLogs(logs) {
    if (!logs || logs.length === 0) {
        logList.innerHTML = '<div class="log-empty">暂无日志</div>';
        return;
    }

    logList.innerHTML = logs.map(log => {
        const time = new Date(log.timestamp * 1000).toLocaleTimeString();
        let data = log.payload;
        if (typeof data === 'string') {
            try { data = JSON.stringify(JSON.parse(data), null, 0); } catch(e) {}
        }
        return `
            <div class="log-entry">
                <span class="log-time">[${time}]</span>
                <span class="log-type">${log.event_type}</span>
                <span class="log-data">${data}</span>
            </div>
        `;
    }).join('');
}

// ===== Actions =====
async function toggleLed(deviceId, ledId, newState) {
    // Optimistic UI update
    const btn = event.target;
    btn.disabled = true;
    btn.textContent = '...';

    const result = await sendCommand(deviceId, 'set_led', {
        led_id: ledId,
        state: newState,
    });

    btn.disabled = false;
    if (result.success) {
        // Refresh will come via WebSocket
        console.log(`[UI] LED ${ledId} set to ${newState}`);
    } else {
        alert('命令发送失败: ' + (result.error || '未知错误'));
        refreshDevices();
    }
}

// ===== Real-time Updates =====
function updateDeviceState(deviceId, data) {
    // Update device in local state
    const dev = state.devices.find(d => d.id === deviceId);
    if (dev) {
        dev.status = 'online';
        dev.last_online = data.ts || Math.floor(Date.now() / 1000);
    }

    // Re-render if this device is selected
    if (state.selectedDeviceId === deviceId) {
        // Update LED states
        if (data.leds) {
            // Find the device and update its led_states
            const dev = state.devices.find(d => d.id === deviceId);
            if (dev) {
                dev.led_states = data.leds.map(led => ({
                    led_index: led.id,
                    state: led.state,
                    brightness: led.brightness,
                }));
            }
        }
        renderDeviceDetail(deviceId);
    }

    // Always update device list
    renderDeviceList();
}

function updateDeviceHeartbeat(deviceId) {
    const dev = state.devices.find(d => d.id === deviceId);
    if (dev) {
        dev.status = 'online';
        dev.last_online = Math.floor(Date.now() / 1000);
        if (state.selectedDeviceId === deviceId) {
            $('detailLastSeen').textContent = new Date().toLocaleString();
            $('detailStatus').textContent = '在线';
            $('detailStatus').className = 'device-badge online';
        }
        renderDeviceList();
    }
}

// ===== Initialization =====
document.addEventListener('DOMContentLoaded', () => {
    connDot.className = 'dot connecting';
    connText.textContent = '连接中...';
    connectWebSocket();

    // Auto-refresh every 10 seconds
    setInterval(refreshDevices, 10000);
});
