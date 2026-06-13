/**
 * Compute Huawei Cloud IoT authentication parameters
 * For "不校验时间戳" mode (signature type = 0)
 * Password = HMACSHA256(deviceSecret, timestamp)
 */
const crypto = require('crypto');

const deviceId = '692fac9a775d2a38186c569b_stm32_v1';
const secret = '3256757668';
const timestamp = '2025010100';  // Fixed timestamp for "no verify" mode

const clientId = `${deviceId}_0_0_${timestamp}`;
const password = crypto.createHmac('sha256', secret).update(timestamp).digest('hex');

console.log('=== Huawei Cloud IoT Auth Parameters ===');
console.log(`Broker:       408791cd86.st1.iotda-device.cn-south-1.myhuaweicloud.com`);
console.log(`Port:         1883`);
console.log(`Device ID:    ${deviceId}`);
console.log(`ClientId:     ${clientId}`);
console.log(`Username:     ${deviceId}`);
console.log(`Password:     ${password}`);
console.log('');
console.log('=== AT+MQTTUSERCFG Command ===');
console.log(`AT+MQTTUSERCFG=0,1,"${clientId}","${deviceId}","${password}",0,0,""`);
console.log('');
console.log('=== AT+MQTTCONN Command ===');
console.log(`AT+MQTTCONN=0,"408791cd86.st1.iotda-device.cn-south-1.myhuaweicloud.com",1883,60,1`);
console.log('');
console.log('=== AT+MQTTSUB Command ===');
console.log(`AT+MQTTSUB=0,"\\$oc/devices/${deviceId}/sys/commands/#",1`);
console.log('');
console.log('=== AT+MQTTPUB (Properties Report) ===');
console.log(`AT+MQTTPUB=0,"\\$oc/devices/${deviceId}/sys/properties/report","{\\"dId\\":\\"${deviceId}\\",\\"leds\\":[{\\"id\\":0,\\"state\\":1}]}",1,0`);
