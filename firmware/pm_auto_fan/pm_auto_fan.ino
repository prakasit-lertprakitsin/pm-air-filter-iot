// =============================================================================
//  pm_auto_fan.ino — เครื่องฟอกอากาศอัจฉริยะ (ฉบับ Smart-Auto)
// -----------------------------------------------------------------------------
//  หน้าที่ของโค้ดนี้คือ "อ่านค่าฝุ่น PM2.5 -> ตัดสินใจ -> สั่งรีเลย์เปิด/ปิดพัดลม"
//
//  ที่มาของโปรเจกต์:
//    เครื่องฟอกอากาศของรุ่นพี่ ม.2 (รร.แสงทอง) ปี 2566 ใช้สวิตช์ manual
//    เปิด-ปิดเอง 2 ตัว (ระบบฟอก / ระบบโอโซน). โปรเจกต์เราต่อยอด:
//    เพิ่มเซ็นเซอร์ + บอร์ดควบคุม เพื่อให้ "เปิดพัดลมอัตโนมัติเมื่อฝุ่นเยอะ"
//    *** ไม่ยุ่งกับระบบโอโซน *** เพราะโอโซนเข้มข้นเกิน 0.25 ppm อันตรายต่อปอด
//
//  ขั้นตอน 3 ขั้น (sense -> decide -> actuate):
//    1. SENSE    : อ่านเฟรมข้อมูล 32 ไบต์จาก PMS7003 ผ่าน SoftwareSerial
//    2. DECIDE   : เก็บค่าลง ring buffer, เฉลี่ย, เปรียบเทียบกับ threshold
//    3. ACTUATE  : เขียน HIGH/LOW ออกขา D1 -> รีเลย์ -> พัดลม AC ติด/ดับ
//
//  ไลบรารีที่ต้องติดตั้งใน Arduino IDE ก่อน compile:
//    • esp8266 board package (Boards Manager)
//    • PMS by Mariusz Kacki / fu-hsi    (Library Manager: ค้นคำว่า "PMS")
//    • SoftwareSerial มาพร้อม ESP8266 core ไม่ต้องติด
//
//  บอร์ดเป้าหมาย:
//    ESP8266 — NodeMCU 1.0 (ESP-12E) หรือ LOLIN(WEMOS) D1 R2 & mini
//    สาย USB-UART ใช้ชิป CP2102 (driver ของ Silicon Labs)
// =============================================================================

#include <Arduino.h>          // ฟังก์ชันพื้นฐาน (digitalWrite, millis, ...)
#include <SoftwareSerial.h>   // จำลอง UART ด้วยซอฟต์แวร์ (ใช้กับ PMS7003)
#include <PMS.h>              // ตัวพาร์เซอร์เฟรม PMS7003 จากไลบรารี fu-hsi

#include "config.h"           // ค่าคงที่ทั้งหมดที่เราตั้งไว้ในไฟล์แยก


// =============================================================================
//  1) ตัวแปร global  — สิ่งที่ทุกฟังก์ชันใช้ร่วมกัน
// =============================================================================

//  pmsSerial = พอร์ตอนุกรมเทียม ใช้คุยกับเซ็นเซอร์
//      (rx, tx) -> รับจากเซ็นเซอร์ที่ D5, ส่งคำสั่งไปเซ็นเซอร์ที่ D6
SoftwareSerial pmsSerial(PIN_PMS_RX, PIN_PMS_TX);

//  pms = ตัวจัดการเฟรมข้อมูลจาก PMS7003 (จากไลบรารี)
//  frame = "กล่อง" ที่ไลบรารีจะเทค่าฝุ่น PM1.0 / PM2.5 / PM10 ลงมาให้เรา
PMS pms(pmsSerial);
PMS::DATA frame;


//  enum class State = "ชนิดข้อมูลแบบมีค่าตายตัว" สำหรับสถานะของระบบ
//      Boot       — ยังไม่ทำอะไร, แค่ตั้งค่าตอนเริ่ม
//      WarmUp     — กำลังอุ่นเครื่อง PMS7003 (30 วินาทีแรก)
//      Monitoring — อุ่นเสร็จแล้ว, รอข้อมูลก้อนแรกตัดสินใจ
//      FanOn      — กำลังสั่งเปิดพัดลม (ฝุ่นเกิน threshold)
//      FanOff     — กำลังสั่งปิดพัดลม (ฝุ่นต่ำกว่า threshold)
//      Fault      — เซ็นเซอร์เงียบผิดปกติ -> ปิดพัดลมเพื่อความปลอดภัย
enum class State : uint8_t { Boot, WarmUp, Monitoring, FanOn, FanOff, Fault };
State state = State::Boot;   // เริ่มต้นที่ Boot


//  Ring buffer = "วงแหวน" เก็บค่าฝุ่นย้อนหลัง N เฟรม
//
//  ทำไมไม่ใช่ค่าจุดเดียว?
//      เพราะค่าฝุ่นจริงๆ มี noise (แกว่ง) เช่น เปิดประตู ฝุ่นพุ่ง 2 วินาที
//      ถ้าเปิดพัดลมทันทีทุกครั้ง จะ "กระตุก" ตลอด
//      ค่าเฉลี่ย 10 เฟรม = ราบเรียบขึ้น ตัดสินใจเสถียรขึ้น
//
//  หลักการ ring buffer:
//      [ . . . . . . . . . . ]   <- array ขนาดคงที่
//        ^---- index หมุนวน 0,1,2,...,9,0,1,...
//      เขียนทับค่าเก่าที่สุดเสมอ -> เก็บเฉพาะ N ตัวล่าสุด
uint16_t sampleBuf[SAMPLE_BUFFER];   // กล่องเก็บค่า PM2.5 ย้อนหลัง
uint8_t  sampleCount = 0;            // ตอนนี้กรอกไปแล้วกี่ตัว (สูงสุด = SAMPLE_BUFFER)
uint8_t  sampleIdx   = 0;            // ครั้งหน้าจะเขียนที่ตำแหน่งไหน


//  ตัวจับเวลา (ใช้ millis() — เวลาเป็น ms ตั้งแต่บอร์ดเปิดเครื่อง)
uint32_t bootMs      = 0;  // เวลาที่เริ่มอุ่นเครื่อง
uint32_t lastFrameMs = 0;  // เวลาที่ได้รับเฟรม valid ล่าสุด
uint32_t lastLoopMs  = 0;  // เวลาที่ลูปทำงานครั้งก่อน (ใช้ rate-limit)


// =============================================================================
//  2) ฟังก์ชันช่วยเหลือ (helper functions)
// =============================================================================

//  setRelay(fanOn) — สั่งรีเลย์เปิด/ปิดพัดลม
//
//  ถ้ารีเลย์เป็น active-LOW : ต้องเขียน LOW ลงขา IN เพื่อให้รีเลย์ทำงาน
//  ถ้ารีเลย์เป็น active-HIGH: ต้องเขียน HIGH
//  เราสลับด้วยตัวแปร RELAY_ACTIVE_LOW ใน config.h
static void setRelay(bool fanOn) {
  const bool level = RELAY_ACTIVE_LOW ? !fanOn : fanOn;
  digitalWrite(PIN_RELAY, level ? HIGH : LOW);
}

//  resetBuffer() — ลบข้อมูลสะสมทั้งหมด ใช้เวลา fault หรือ reset
static void resetBuffer() {
  sampleCount = 0;
  sampleIdx = 0;
}

//  pushSample(pm25) — ใส่ค่าใหม่ลง ring buffer
//
//  ขั้นตอน:
//    1. เขียนค่าทับที่ตำแหน่ง sampleIdx
//    2. เลื่อน sampleIdx ไปข้างหน้า (วนกลับเมื่อเกินขนาด)
//    3. นับว่ากรอกได้กี่ตัวแล้ว (จนกว่าจะเต็ม)
//
//  operator % คือ "หารเอาเศษ" -> ทำให้ index วน 0..N-1 อัตโนมัติ
static void pushSample(uint16_t pm25) {
  sampleBuf[sampleIdx] = pm25;
  sampleIdx = (sampleIdx + 1) % SAMPLE_BUFFER;
  if (sampleCount < SAMPLE_BUFFER) sampleCount++;
}

//  bufferMean() — คำนวณค่าเฉลี่ยของทุกตัวที่อยู่ใน buffer ตอนนี้
//
//  ใช้ uint32_t เก็บผลรวมเพื่อป้องกัน overflow
//  (สมมุติเก็บ 10 ค่า × 1000 µg/m³ = 10,000 -> ปลอดภัยใน 32-bit)
static uint16_t bufferMean() {
  if (sampleCount == 0) return 0;   // ยังไม่มีข้อมูล -> ถือว่า 0
  uint32_t sum = 0;
  for (uint8_t i = 0; i < sampleCount; i++) sum += sampleBuf[i];
  return static_cast<uint16_t>(sum / sampleCount);
}

//  tryReadFrame(pm25Out) — พยายามอ่าน 1 เฟรมจากเซ็นเซอร์
//
//  คืน true ถ้าสำเร็จ (เฟรม checksum ถูก) -> ค่า PM2.5 ถูกใส่ใน pm25Out
//  คืน false ถ้าหมดเวลา (READ_TIMEOUT_MS) หรือเฟรมเสีย
//
//  pms.requestRead()     = ส่งคำสั่งให้เซ็นเซอร์ตอบ
//  pms.readUntil(...)    = รอจนได้เฟรมหรือหมดเวลา (blocking)
//  frame.PM_AE_UG_2_5    = ค่า PM2.5 หน่วย µg/m³ ในมาตรฐาน atmospheric
static bool tryReadFrame(uint16_t &pm25Out) {
  pms.requestRead();
  if (!pms.readUntil(frame, READ_TIMEOUT_MS)) return false;
  pm25Out = frame.PM_AE_UG_2_5;
  return true;
}

//  stateName(s) — แปลง enum เป็นข้อความ ใช้พิมพ์ debug log ให้อ่านง่าย
static const char *stateName(State s) {
  switch (s) {
    case State::Boot:       return "Boot";
    case State::WarmUp:     return "WarmUp";
    case State::Monitoring: return "Monitoring";
    case State::FanOn:      return "FanOn";
    case State::FanOff:     return "FanOff";
    case State::Fault:      return "Fault";
  }
  return "?";
}


// =============================================================================
//  3) setup() — รันครั้งเดียวตอนบอร์ดเปิดเครื่อง / reset
// =============================================================================
//
//  สิ่งที่ต้องทำเป็นอันดับแรก: "พัดลมต้องดับ" (fail-safe)
//  เพราะตอนบอร์ดเริ่มทำงาน เรายังไม่รู้ค่าฝุ่นเลย — เปิดทิ้งไว้ก็ไม่มีประโยชน์
//
//  ลำดับการเซ็ตขารีเลย์สำคัญมาก:
//    1. digitalWrite ก่อน  -> ตั้งระดับสัญญาณไว้รอ
//    2. pinMode OUTPUT ทีหลัง -> พอกลายเป็น output ระดับที่ตั้งไว้จะ active ทันที
//  ถ้าทำสลับลำดับ ขาจะลอย 1 ไมโครวินาที = รีเลย์อาจติดวูบ
//
void setup() {
  // เปิดพอร์ตอนุกรมหลัก (USB) — ใช้พิมพ์ log ไป Serial Monitor
  Serial.begin(DEBUG_BAUD);
  Serial.println();
  Serial.println(F("[pm_auto_fan] boot — เครื่องฟอกอากาศอัจฉริยะ"));

  // ตั้งระดับ "ปิด" ก่อน แล้วค่อยให้ขาเป็น OUTPUT
  digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW);
  pinMode(PIN_RELAY, OUTPUT);

  // เปิด UART เทียม @ 9600 baud (มาตรฐาน Plantower)
  pmsSerial.begin(9600);

  // โหมด passive: เซ็นเซอร์จะส่งข้อมูล "ต่อเมื่อเราขอ" เท่านั้น
  // ดีกว่า active mode (ส่งตลอด ~1 Hz) ตรงที่เราคุมจังหวะลูปได้
  pms.passiveMode();

  // ปลุกเซ็นเซอร์จาก sleep (ถ้าตื่นอยู่แล้วก็ไม่เป็นไร)
  pms.wakeUp();

  bootMs      = millis();   // จดเวลาเริ่ม
  lastFrameMs = bootMs;     // ยังไม่มีเฟรม -> ตั้งเป็น "วินาทีนี้" กันหลุด Fault ทันที
  state       = State::WarmUp;  // เปลี่ยนสถานะเป็นอุ่นเครื่อง
}


// =============================================================================
//  4) loop() — รันวนซ้ำเรื่อย ๆ
// =============================================================================
//
//  วงจรลูปหลักของ Arduino: setup() ทำครั้งเดียว, loop() ทำซ้ำตลอด
//
//  เรา rate-limit ลูปด้วย LOOP_INTERVAL_MS = 1000 ms
//  ทำให้ทำงานจริง 1 ครั้ง / วินาที พอดีกับจังหวะ PMS7003
//
void loop() {
  const uint32_t now = millis();   // เวลาปัจจุบัน (ms ตั้งแต่ boot)

  // ถ้ายังไม่ครบเวลา 1 วินาทีจากรอบที่แล้ว -> ออกจากลูป
  // (loop() จะถูกเรียกซ้ำทันทีโดยอัตโนมัติ)
  if (now - lastLoopMs < LOOP_INTERVAL_MS) return;
  lastLoopMs = now;

  // --- 4.1) SENSE: ลองอ่านเฟรม ---
  uint16_t pm25 = 0;
  const bool gotFrame = tryReadFrame(pm25);

  // ถ้าได้เฟรมที่ valid: เก็บลง buffer และจดเวลา
  if (gotFrame) {
    pushSample(pm25);
    lastFrameMs = now;
  }

  // --- 4.2) ตรวจ Fault (เซ็นเซอร์เงียบนานเกินไป) ---
  //
  //  เงื่อนไข: ไม่ได้รับเฟรม valid นานเกิน FAULT_TIMEOUT_MS
  //  ยกเว้นช่วง WarmUp (ปกติเซ็นเซอร์ก็ยังไม่ส่งข้อมูล)
  //  -> เข้าสถานะ Fault, ปิดพัดลม, ล้าง buffer
  if (state != State::WarmUp && (now - lastFrameMs) > FAULT_TIMEOUT_MS) {
    state = State::Fault;
    setRelay(false);   // เซฟตี้ก่อน
    resetBuffer();
    Serial.println(F("[pm_auto_fan] fault: ไม่ได้รับเฟรมจากเซ็นเซอร์เกินเวลา"));
    return;             // จบรอบนี้ไปก่อน
  }

  // --- 4.3) DECIDE + ACTUATE: ตามสถานะปัจจุบัน ---
  switch (state) {

    case State::WarmUp:
      // ระหว่างอุ่นเครื่อง: ไม่ทำอะไรกับรีเลย์
      // พอครบ 30 วินาที -> ไป Monitoring
      if (now - bootMs >= WARMUP_MS) {
        state = State::Monitoring;
        Serial.println(F("[pm_auto_fan] อุ่นเครื่องเสร็จ — เริ่มอ่านค่าฝุ่นได้"));
      }
      break;

    case State::Monitoring:
    case State::FanOn:
    case State::FanOff: {
      // 3 สถานะนี้ใช้ logic เดียวกัน — ตัดสินจากค่าเฉลี่ยใน buffer
      if (!gotFrame) break;   // ไม่มีข้อมูลใหม่ -> ข้าม

      const uint16_t avg = bufferMean();

      //  Hysteresis logic:
      //    avg ≥ 35  และยังไม่ใช่ FanOn -> สั่งเปิด
      //    avg ≤ 20  และยังไม่ใช่ FanOff -> สั่งปิด
      //    ระหว่าง 20–35 -> ไม่เปลี่ยนสถานะ (คงเดิม)
      if (avg >= PM25_TURN_ON && state != State::FanOn) {
        state = State::FanOn;
        setRelay(true);
      } else if (avg <= PM25_TURN_OFF && state != State::FanOff) {
        state = State::FanOff;
        setRelay(false);
      }

      // พิมพ์ log บรรทัดสรุปทุกรอบ — ดูจาก Serial Monitor ได้
      // ตัวอย่าง: [pm_auto_fan] state=FanOn pm25=68 avg=42
      Serial.printf("[pm_auto_fan] state=%s pm25=%u avg=%u\n",
                    stateName(state), pm25, avg);
      break;
    }

    case State::Fault:
      // ถ้าเซ็นเซอร์ "กลับมาพูดได้" อีกครั้ง -> รีเซ็ตและอุ่นใหม่
      // (เผื่อเซ็นเซอร์เพิ่งถูกเสียบสายกลับ ฯลฯ)
      if (gotFrame) {
        bootMs = now;
        state  = State::WarmUp;
        Serial.println(F("[pm_auto_fan] เซ็นเซอร์กลับมาทำงาน — อุ่นเครื่องใหม่"));
      }
      break;

    case State::Boot:
      // ไม่ควรมาถึงตรงนี้ — setup() เปลี่ยนเป็น WarmUp ไปแล้ว
      // ใส่ไว้กัน enum case ขาด ทำให้คอมไพเลอร์ไม่เตือน
      break;
  }
}
