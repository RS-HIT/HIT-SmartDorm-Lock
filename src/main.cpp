/**
 * 智能宿舍门锁 - V5.2 (全功能终极版)
 * ----------------------------------------------------
 * 功能清单：
 * 1. [混合名单] Static(硬编码) + Dynamic(NVS存储) 双重鉴权。
 * 2. [系统监控] 网页实时显示 NFC 状态、WiFi 信号、系统运行时间。
 * 3. [远程维护] 支持网页端一键重启 ESP32。
 * 4. [交互优化] 弹窗式操作，防止误触。
 */

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_PN532.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>

// ================= 1. 硬件与参数 =================
#define PN532_SCK   18
#define PN532_MISO  19
#define PN532_MOSI  23
#define PN532_SS    5
#define SERVO_PIN   15    
#define BUZZER_PIN  25    
#define BUZZER_CHANNEL 8  

const char* ssid     = "YOUR_WIFI_SSID";      
const char* password = "YOUR_WIFI_PASSWORD"; 
const char* hostName = "doorHIT"; 

#define DOOR_OPEN_ANGLE 180 
#define DOOR_CLOSE_ANGLE 0   

// ================= 2. 用户数据结构 =================
struct UserInfo {
  char name[32];      // 名字
  uint8_t uid[7];     // UID
  uint8_t uidLen;     // UID 长度
};

// --- List A: 静态白名单 (不可删，最高权限) ---
const UserInfo static_users[] = {
  { "管理员", {0x7A, 0xAE, 0x23, 0x07}, 4 },
  //...
};
const int static_count = sizeof(static_users) / sizeof(static_users[0]);

// --- List B: 动态白名单 (NVS存储) ---
#define MAX_DYNAMIC_USERS 50  
UserInfo dynamic_users[MAX_DYNAMIC_USERS]; 
int dynamic_count = 0;

// ================= 3. 全局对象 =================
WebServer server(80);
Adafruit_PN532 nfc(PN532_SS); 
Servo myServo;
Preferences preferences; 

bool nfc_online = false;
bool is_learning = false;
String pending_name = "";
unsigned long nfc_cooldown = 0; 
unsigned long door_timer = 0;

enum DoorState { STATE_LOCKED, STATE_OPENING, STATE_WAITING, STATE_CLOSING };
DoorState current_door_state = STATE_LOCKED;

// ================= 4. NVS 存储管理 =================

void saveDynamicUsers() {
  preferences.begin("door_db", false);
  preferences.putBytes("data", (uint8_t*)dynamic_users, sizeof(dynamic_users));
  preferences.putInt("count", dynamic_count);
  preferences.end();
  Serial.printf("[DB] 已保存 %d 位动态用户\n", dynamic_count);
}

void loadDynamicUsers() {
  preferences.begin("door_db", true);
  dynamic_count = preferences.getInt("count", 0);
  if (dynamic_count > MAX_DYNAMIC_USERS) dynamic_count = MAX_DYNAMIC_USERS;
  if (dynamic_count > 0) {
    preferences.getBytes("data", (uint8_t*)dynamic_users, sizeof(dynamic_users));
  }
  preferences.end();
  Serial.printf("[DB] 加载完成: 静态 %d + 动态 %d\n", static_count, dynamic_count);
}

bool addDynamicUser(String name, uint8_t *uid, uint8_t len) {
  if (dynamic_count >= MAX_DYNAMIC_USERS) return false;
  name.toCharArray(dynamic_users[dynamic_count].name, 32);
  memcpy(dynamic_users[dynamic_count].uid, uid, len);
  dynamic_users[dynamic_count].uidLen = len;
  dynamic_count++;
  saveDynamicUsers(); 
  return true;
}

void deleteDynamicUser(int index) {
  if (index < 0 || index >= dynamic_count) return;
  for (int i = index; i < dynamic_count - 1; i++) {
    dynamic_users[i] = dynamic_users[i+1];
  }
  dynamic_count--;
  saveDynamicUsers();
}

// ================= 5. 核心验证逻辑 =================

String checkAllLists(uint8_t *uid, uint8_t len) {
  // 1. 查静态
  for (int i = 0; i < static_count; i++) {
    if (static_users[i].uidLen == len && memcmp(static_users[i].uid, uid, len) == 0) 
      return String(static_users[i].name);
  }
  // 2. 查动态
  for (int i = 0; i < dynamic_count; i++) {
    if (dynamic_users[i].uidLen == len && memcmp(dynamic_users[i].uid, uid, len) == 0) 
      return String(dynamic_users[i].name);
  }
  return "";
}

// ================= 6. 辅助函数 =================
void playTone(int freq, int duration) {
  if (freq > 0) ledcWriteTone(BUZZER_CHANNEL, freq); 
  else ledcWrite(BUZZER_CHANNEL, 0); 
  delay(duration);
  ledcWrite(BUZZER_CHANNEL, 0); 
}

void triggerDoorOpen() {
  if (current_door_state == STATE_LOCKED || current_door_state == STATE_CLOSING) {
    current_door_state = STATE_OPENING;
  }
}

// ================= 7. Web 界面 (增强版) =================

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>HIT 智能门禁控制台</title>
  <style>
    body { font-family: 'Segoe UI', sans-serif; background: #f4f4f9; text-align: center; padding: 10px; color:#333; }
    .container { background: white; max-width: 600px; margin: auto; padding: 20px; border-radius: 12px; box-shadow: 0 4px 15px rgba(0,0,0,0.08); }
    
    /* 状态栏样式 */
    .status-bar { display:flex; flex-wrap:wrap; justify-content:space-between; background:#e8f0fe; padding:10px; border-radius:8px; font-size:13px; margin-bottom:15px; }
    .status-item { margin: 5px; font-weight: bold; color: #555; }
    .status-ok { color: green; } .status-err { color: red; }

    /* 表格样式 */
    table { width: 100%; border-collapse: collapse; margin-top: 15px; font-size: 14px;}
    th, td { border-bottom: 1px solid #eee; padding: 10px; text-align: center; }
    th { background-color: #f8f9fa; color: #666; }
    
    /* 徽章与按钮 */
    .badge { padding: 3px 8px; border-radius: 12px; font-size: 11px; color: white; }
    .b-static { background: #607d8b; } .b-dynamic { background: #4CAF50; }
    
    button { cursor: pointer; border: none; border-radius: 6px; transition: 0.2s; }
    .btn-del { background: #ff4d4d; color: white; padding: 5px 10px; }
    .btn-add { background: #2196F3; color: white; padding: 12px; width: 100%; font-size: 16px; margin-top: 5px; }
    .btn-open { background: #009688; color: white; padding: 12px; width: 48%; font-size: 16px; }
    .btn-reboot { background: #795548; color: white; padding: 12px; width: 48%; font-size: 16px; }
    
    input { padding: 10px; width: 65%; border: 1px solid #ddd; border-radius: 6px; outline: none; }
    input:focus { border-color: #2196F3; }
  </style>
</head>
<body>
  <div class="container">
    <h2>🏠 HIT 门禁管理系统 V5.2</h2>
    
    <div class="status-bar">
      <div class="status-item">NFC: <span id="nfc_disp">检测中...</span></div>
      <div class="status-item">运行: <span id="uptime_disp">00:00:00</span></div>
      <div class="status-item">模式: <span id="mode_disp">正常</span></div>
    </div>

    <div style="background:#fff8e1; padding:15px; border-radius:8px; border:1px solid #ffe0b2;">
      <h3 style="margin:0 0 10px 0; color:#f57c00;">➕ 录入新卡</h3>
      <input type="text" id="new_name" placeholder="请输入姓名 (例: 访客)">
      <button class="btn-add" onclick="startLearn()">点击开始录入</button>
      <div id="msg_box" style="margin-top:8px; font-size:14px; color:#d84315;"></div>
    </div>

    <h3 style="text-align:left; margin-bottom:5px;">📋 授权名单</h3>
    <table id="user_table">
      <thead><tr><th>类型</th><th>姓名</th><th>操作</th></tr></thead>
      <tbody></tbody>
    </table>

    <hr style="margin: 20px 0; border:0; border-top:1px solid #eee;">
    
    <div style="display:flex; justify-content:space-between;">
      <button class="btn-open" onclick="remoteOpen()">🔓 远程开门</button>
      <button class="btn-reboot" onclick="rebootSys()">🔄 重启系统</button>
    </div>
  </div>

<script>
  window.onload = function() { loadList(); setInterval(updateStatus, 1000); };

  // 1. 获取用户列表
  function loadList() {
    fetch('/api/list').then(res => res.json()).then(data => {
        const tbody = document.querySelector('#user_table tbody');
        tbody.innerHTML = '';
        data.forEach(u => {
          const badge = u.type==='static' ? '<span class="badge b-static">固</span>' : '<span class="badge b-dynamic">动</span>';
          const delBtn = u.type==='static' 
            ? '<span style="color:#ccc">--</span>' 
            : `<button class="btn-del" onclick="delUser(${u.idx})">删</button>`;
          tbody.innerHTML += `<tr><td>${badge}</td><td>${u.name}</td><td>${delBtn}</td></tr>`;
        });
    });
  }

  // 2. 实时状态轮询 (包含 uptime, nfc)
  function updateStatus() {
    fetch('/api/status').then(res => res.json()).then(d => {
      // 格式化时间
      let s = d.uptime;
      let h = Math.floor(s / 3600);
      s %= 3600;
      let m = Math.floor(s / 60);
      s %= 60;
      let timeStr = (h<10?'0'+h:h) + ':' + (m<10?'0'+m:m) + ':' + (s<10?'0'+s:s);

      document.getElementById('uptime_disp').innerText = timeStr;
      document.getElementById('nfc_disp').innerHTML = d.nfc ? '<b class="status-ok">在线</b>' : '<b class="status-err">离线</b>';
      document.getElementById('mode_disp').innerText = d.learning ? '录入中...' : '待机';
    });
  }

  // 3. 交互功能
  function startLearn() {
    const name = document.getElementById('new_name').value;
    if(!name) { alert("请先填写名字！"); return; }
    fetch('/api/learn?name=' + encodeURIComponent(name)).then(r=>r.text()).then(m => {
      document.getElementById('msg_box').innerText = "⚠️ 请刷卡..." + m;
    });
  }

  function delUser(idx) {
    if(confirm("确定删除该用户？")) fetch('/api/delete?index='+idx).then(loadList);
  }

  function remoteOpen() { fetch('/api/open').then(()=>alert('门已开')); }
  
  function rebootSys() {
    if(confirm("确定重启单片机？(WiFi将短暂断开)")) {
      fetch('/api/reboot');
      alert("正在重启...页面将在10秒后刷新");
      setTimeout(() => location.reload(), 10000);
    }
  }
</script>
</body>
</html>
)rawliteral";

// ================= 8. API 接口实现 =================

// 处理根目录
void handleRoot() { server.send(200, "text/html", INDEX_HTML); }

// [新] 状态接口：返回 uptime, NFC状态等
void handleStatus() {
  String json = "{";
  json += "\"nfc\":" + String(nfc_online ? "true" : "false") + ",";
  json += "\"learning\":" + String(is_learning ? "true" : "false") + ",";
  json += "\"uptime\":" + String(millis() / 1000); // 发送系统启动后的秒数
  json += "}";
  server.send(200, "application/json", json);
}

// [新] 重启接口
void handleReboot() {
  server.send(200, "text/plain", "Rebooting...");
  delay(100); // 给WiFi一点时间发送响应
  ESP.restart();
}

void handleList() {
  String json = "[";
  bool first = true;
  // Static
  for (int i = 0; i < static_count; i++) {
    if (!first) json += ",";
    json += "{\"type\":\"static\",\"idx\":-1,\"name\":\"" + String(static_users[i].name) + "\"}";
    first = false;
  }
  // Dynamic
  for (int i = 0; i < dynamic_count; i++) {
    if (!first) json += ",";
    json += "{\"type\":\"dynamic\",\"idx\":" + String(i) + ",\"name\":\"" + String(dynamic_users[i].name) + "\"}";
    first = false;
  }
  json += "]";
  server.send(200, "application/json", json);
}

void handleDelete() {
  if (server.hasArg("index")) {
    int idx = server.arg("index").toInt();
    if (idx >= 0) { deleteDynamicUser(idx); server.send(200, "text/plain", "OK"); }
  }
}

void handleLearn() {
  if (server.hasArg("name")) {
    pending_name = server.arg("name");
    is_learning = true;
    server.send(200, "text/plain", "OK");
  }
}

void handleOpen() { triggerDoorOpen(); server.send(200, "text/plain", "OK"); }

// ================= 9. 主程序 =================
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== HIT SmartLock V5.2 ===");

  loadDynamicUsers();

  // 1. 舵机与蜂鸣器
  ESP32PWM::allocateTimer(0); ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2); ESP32PWM::allocateTimer(3);
  myServo.setPeriodHertz(50);
  myServo.attach(SERVO_PIN, 500, 2500);
  myServo.write(DOOR_CLOSE_ANGLE);

  ledcSetup(BUZZER_CHANNEL, 2000, 8);
  ledcAttachPin(BUZZER_PIN, BUZZER_CHANNEL);

  // 2. NFC 初始化
  nfc.begin();
  if (!nfc.getFirmwareVersion()) {
    Serial.println("❌ NFC Failure");
    nfc_online = false;
  } else {
    nfc.SAMConfig();
    nfc_online = true;
    Serial.println("✅ NFC Online");
  }

  // 3. WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\n✅ WiFi: " + WiFi.localIP().toString());
  MDNS.begin(hostName);

  // 4. 路由注册
  server.on("/", handleRoot);
  server.on("/api/list", handleList);
  server.on("/api/status", handleStatus); // [新]
  server.on("/api/reboot", handleReboot); // [新]
  server.on("/api/delete", handleDelete);
  server.on("/api/learn", handleLearn);
  server.on("/api/open", handleOpen);
  server.begin();
}

void loop() {
  server.handleClient();
  unsigned long current_millis = millis();

  // --- 状态机：门控 ---
  switch (current_door_state) {
    case STATE_OPENING:
      myServo.write(DOOR_OPEN_ANGLE);
      playTone(2000, 100);
      door_timer = current_millis;
      current_door_state = STATE_WAITING;
      break;
    case STATE_WAITING:
      if (current_millis - door_timer > 5000) current_door_state = STATE_CLOSING;
      break;
    case STATE_CLOSING:
      myServo.write(DOOR_CLOSE_ANGLE);
      playTone(1000, 100);
      current_door_state = STATE_LOCKED;
      break;
    case STATE_LOCKED: break;
  }

  // --- 逻辑：读卡 ---
  if (nfc_online && current_door_state == STATE_LOCKED && (current_millis - nfc_cooldown > 1000)) {
    uint8_t uid[7];
    uint8_t uidLen;
    
    if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, 50)) {
      if (is_learning) {
        if (checkAllLists(uid, uidLen) != "") {
          playTone(200, 100); delay(100); playTone(200, 100);
        } else {
          if (addDynamicUser(pending_name, uid, uidLen)) {
            playTone(3000, 500);
            is_learning = false;
            pending_name = "";
          }
        }
      } else {
        if (checkAllLists(uid, uidLen) != "") triggerDoorOpen();
        else playTone(200, 200);
      }
      nfc_cooldown = current_millis;
    }
  }
}