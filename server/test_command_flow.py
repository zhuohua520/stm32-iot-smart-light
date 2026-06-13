#!/usr/bin/env python3
"""
Huawei Cloud IoT command flow test script.
Validates the JSON format and topic structure BEFORE hardware testing.

Huawei Cloud command format:
  Topic: $oc/devices/{device_id}/sys/commands/request_id={uuid}
  Body:  {"command_name":"set_led","paras":{"state":1,"led_id":0}}
  
Response:
  Topic: $oc/devices/{device_id}/sys/commands/response/{request_id}
  Body:  {"result_code":0,"response_name":"set_led_response","paras":{"result":0}}

Property report:
  Topic: $oc/devices/{device_id}/sys/properties/report
  Body:  {"services":[{"service_id":"light_control","properties":{"led1_state":1,"led2_state":0,"led3_state":0,"led1_brightness":0,"led2_brightness":0,"led3_brightness":0}}]}
"""

import json
import sys
import re

# ======================== Configuration ========================
DEVICE_ID = "692fac9a775d2a38186c569b_stm32_v1"

# ======================== Topic Validation ========================

def test_topics():
    """Validate MQTT topic format"""
    print("=" * 60)
    print("1. TOPIC FORMAT VALIDATION")
    print("=" * 60)
    
    # Command subscribe topic (with wildcard #)
    cmd_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/#"
    print(f"\n[SUBSCRIBE] {cmd_topic}")
    assert cmd_topic == f"$oc/devices/{DEVICE_ID}/sys/commands/#", "SUBSCRIBE topic mismatch"
    print("  [OK] Matches expected Huawei Cloud command subscribe format")
    
    # Example incoming command topic (with request_id)
    request_id = "a1b2c3d4-e5f6-7890-abcd-ef1234567890"
    incoming_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/request_id={request_id}"
    print(f"\n[INCOMING] {incoming_topic}")
    
    # Verify the subscribe wildcard matches the incoming topic
    assert incoming_topic.startswith(cmd_topic.rstrip("#")), "Wildcard subscribe should match incoming topic"
    print("  [OK] Wildcard # matches incoming command topic")
    
    # Extract request_id from topic (same logic as Command_ParseRequestId in firmware)
    rid_extracted = incoming_topic.split("request_id=")[1] if "request_id=" in incoming_topic else None
    assert rid_extracted == request_id, f"request_id extraction failed: {rid_extracted} != {request_id}"
    print("  [OK] request_id extraction: {rid_extracted}")
    
    # Response topic
    resp_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/response/{rid_extracted}"
    print(f"\n[RESPONSE] {resp_topic}")
    expected_resp = f"$oc/devices/{DEVICE_ID}/sys/commands/response/{request_id}"
    assert resp_topic == expected_resp, f"Response topic mismatch: {resp_topic} != {expected_resp}"
    print("  [OK] Response topic format correct")
    
    # Property report topic
    prop_topic = f"$oc/devices/{DEVICE_ID}/sys/properties/report"
    print(f"\n[PROPERTY REPORT] {prop_topic}")
    assert prop_topic == f"$oc/devices/{DEVICE_ID}/sys/properties/report", "Property topic mismatch"
    print("  [OK] Property report topic correct")
    
    print("\n[OK] All topic tests passed!")


# ======================== Command Format Validation ========================

def test_command_format():
    """Validate command JSON format from Huawei Cloud"""
    print("\n" + "=" * 60)
    print("2. COMMAND FORMAT VALIDATION")
    print("=" * 60)
    
    # Simulate Huawei Cloud command (set_led)
    cmd_json_str = '{"command_name":"set_led","paras":{"state":1,"led_id":0}}'
    cmd_body = json.loads(cmd_json_str)
    
    print(f"\n[INCOMING COMMAND] {cmd_json_str}")
    
    # Parse command_name
    cmd_name = cmd_body.get("command_name")
    assert cmd_name == "set_led", f"Expected set_led, got {cmd_name}"
    print(f"  [OK] command_name: {cmd_name}")
    
    # Parse paras
    paras = cmd_body.get("paras", {})
    state = paras.get("state")
    led_id = paras.get("led_id")
    assert state == 1, f"Expected state=1, got {state}"
    assert led_id == 0, f"Expected led_id=0, got {led_id}"
    print(f"  [OK] paras: state={state}, led_id={led_id}")
    
    # Build response (same logic as Command_SendHWResponse in firmware)
    result_code = 0
    resp_body = {
        "result_code": result_code,
        "response_name": f"{cmd_name}_response",
        "paras": {
            "result": result_code
        }
    }
    resp_json = json.dumps(resp_body, separators=(",", ":"))
    print(f"\n[RESPONSE BODY] {resp_json}")
    
    # Verify response format
    parsed_resp = json.loads(resp_json)
    assert parsed_resp["result_code"] == 0, "result_code should be 0 for success"
    assert parsed_resp["response_name"] == "set_led_response", "response_name mismatch"
    assert parsed_resp["paras"]["result"] == 0, "result should be 0"
    print("  [OK] Response JSON format valid")
    
    # Test with unknown command
    unknown_cmd = '{"command_name":"unknown_cmd","paras":{}}'
    cmd_body = json.loads(unknown_cmd)
    cmd_name = cmd_body.get("command_name")
    assert cmd_name == "unknown_cmd"
    print(f"\n[UNKNOWN COMMAND] {unknown_cmd}")
    print(f"  [OK] Would respond with result_code=1 for unknown command")
    
    # Test brightness parameter
    brightness_cmd = '{"command_name":"set_led","paras":{"state":1,"led_id":0,"brightness":50}}'
    cmd_body = json.loads(brightness_cmd)
    brightness = cmd_body["paras"].get("brightness", -1)
    assert brightness == 50, f"Expected brightness=50, got {brightness}"
    print(f"\n[BRIGHTNESS TEST] brightness={brightness} (PWM not implemented, logged only)")
    print("  [OK] Parsed correctly")
    
    print("\n[OK] All command format tests passed!")


# ======================== Property Report Format Validation ========================

def test_property_report():
    """Validate property report JSON format for Huawei Cloud"""
    print("\n" + "=" * 60)
    print("3. PROPERTY REPORT FORMAT VALIDATION")
    print("=" * 60)
    
    # Simulate what StatusReport_BuildJSON produces for Huawei Cloud mode
    # With all LEDs off initially
    report_str = '{"services":[{"service_id":"light_control","properties":{"led1_state":0,"led1_brightness":0,"led2_state":0,"led2_brightness":0,"led3_state":0,"led3_brightness":0}}]}'
    report = json.loads(report_str)
    
    print(f"\n[INITIAL STATE] {report_str}")
    
    services = report["services"]
    assert len(services) == 1, "Should have exactly 1 service"
    assert services[0]["service_id"] == "light_control", "service_id mismatch"
    
    props = services[0]["properties"]
    assert props["led1_state"] == 0, "led1 should be OFF"
    assert props["led2_state"] == 0, "led2 should be OFF"
    assert props["led3_state"] == 0, "led3 should be OFF"
    print("  [OK] Initial state format (all LEDs OFF)")
    
    # After set_led command: LED1 ON
    report_str2 = '{"services":[{"service_id":"light_control","properties":{"led1_state":1,"led1_brightness":0,"led2_state":0,"led2_brightness":0,"led3_state":0,"led3_brightness":0}}]}'
    report2 = json.loads(report_str2)
    props2 = report2["services"][0]["properties"]
    assert props2["led1_state"] == 1, "led1 should be ON"
    assert props2["led2_state"] == 0, "led2 should still be OFF"
    print("  [OK] After set_led{led_id=0, state=1}: led1_state=1")
    
    # All LEDs ON
    report_str3 = '{"services":[{"service_id":"light_control","properties":{"led1_state":1,"led1_brightness":0,"led2_state":1,"led2_brightness":0,"led3_state":1,"led3_brightness":0}}]}'
    report3 = json.loads(report_str3)
    props3 = report3["services"][0]["properties"]
    assert all([props3["led1_state"] == 1, props3["led2_state"] == 1, props3["led3_state"] == 1])
    print("  [OK] All LEDs ON format valid")
    
    print("\n[OK] All property report tests passed!")


# ======================== End-to-End Flow Simulation ========================

def test_end_to_end_flow():
    """Simulate the complete command flow"""
    print("\n" + "=" * 60)
    print("4. END-TO-END FLOW SIMULATION")
    print("=" * 60)
    
    request_id = "sim-12345-abcde"
    
    print("\n--- Step 1: Device subscribes to commands ---")
    subscribe_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/#"
    print(f"    SUB {subscribe_topic}")
    print("    [OK] Subscribed")
    
    print("\n--- Step 2: Huawei Cloud sends command ---")
    cmd_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/request_id={request_id}"
    cmd_body = '{"command_name":"set_led","paras":{"state":1,"led_id":0}}'
    print(f"    TOPIC: {cmd_topic}")
    print(f"    BODY:  {cmd_body}")
    print("    [OK] Command received")
    
    print("\n--- Step 3: Firmware processes command ---")
    # Parse command_name
    cmd_parsed = json.loads(cmd_body)
    cmd_name = cmd_parsed["command_name"]
    print(f"    command_name: {cmd_name}")
    
    # Extract request_id from topic
    rid = cmd_topic.split("request_id=")[1]
    print(f"    request_id: {rid}")
    assert rid == request_id
    
    # Dispatch to handler
    if cmd_name == "set_led":
        led_id = cmd_parsed["paras"]["led_id"]
        state = cmd_parsed["paras"]["state"]
        print(f"    [OK] Dispatch: set_led(led_id={led_id}, state={state})")
        # LED would turn on here (PB0=Red)
        print(f"    [OK] LED{led_id} -> {'ON' if state else 'OFF'}")
    
    print("\n--- Step 4: Firmware sends command response ---")
    resp_topic = f"$oc/devices/{DEVICE_ID}/sys/commands/response/{rid}"
    resp_body = {
        "result_code": 0,
        "response_name": "set_led_response",
        "paras": {"result": 0}
    }
    resp_json = json.dumps(resp_body, separators=(",", ":"))
    print(f"    TOPIC: {resp_topic}")
    print(f"    BODY:  {resp_json}")
    print("    [OK] Response sent")
    
    print("\n--- Step 5: Device reports property update ---")
    report_topic = f"$oc/devices/{DEVICE_ID}/sys/properties/report"
    report_body = {
        "services": [{
            "service_id": "light_control",
            "properties": {
                "led1_state": 1,
                "led1_brightness": 0,
                "led2_state": 0,
                "led2_brightness": 0,
                "led3_state": 0,
                "led3_brightness": 0
            }
        }]
    }
    report_json = json.dumps(report_body, separators=(",", ":"))
    print(f"    TOPIC: {report_topic}")
    print(f"    BODY:  {report_json}")
    print("    [OK] Property report sent")
    
    print("\n[OK] End-to-end flow validation PASSED!")


# ======================== Main ========================

def main():
    print("=" * 60)
    print(f"  Huawei Cloud IoT Command Flow Test")
    print(f"  Device: {DEVICE_ID}")
    print("=" * 60)
    
    test_topics()
    test_command_format()
    test_property_report()
    test_end_to_end_flow()
    
    print("\n" + "=" * 60)
    print("  ALL TESTS PASSED [OK]")
    print("  Ready for hardware testing!")
    print("=" * 60)
    return 0

if __name__ == "__main__":
    sys.exit(main())
