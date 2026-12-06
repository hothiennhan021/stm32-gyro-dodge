/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : GYRO DODGE - FORCE UART FIX (Terminal OK)
  * Fixes:
  * 1) Force USART1 init in main.c (PA9/PA10), ignore MSP.
  * 2) setvbuf AFTER UART init.
  * 3) _write waits TX complete, big timeout.
  * 4) Force reset + DeInit UART to avoid stale state.
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>   // <<< ADD
#include "stm32f429i_discovery.h"
#include "stm32f429i_discovery_lcd.h"
#include "stm32f429i_discovery_sdram.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef struct {
    float x, y;
    float old_x, old_y;
    float vx, vy;
    int flash_timer;
    uint32_t score;
} Player_t;

typedef struct {
    float x, y;
    float old_x, old_y;
    float vx, vy;
    int active;
} Fireball_t;

typedef enum { STATE_MENU, STATE_PLAYING, STATE_GAMEOVER } GameState_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define FB_ADDR             ((uint32_t)0xD0000000)

// === CONFIG ===
#define FPS_EST             50
#define FLASH_COOLDOWN      (10 * FPS_EST)
#define FLASH_DIST          65.0f

#define PLAYER_R            10
#define FIREBALL_R          7
#define MAX_FIREBALLS       15

#define SPAWN_RATE_START    50
#define SPAWN_RATE_MIN      10
#define PLAYER_SPEED        0.14f
#define GYRO_DEADZONE       4.0f

#define SAFE_MARGIN         4

// COLORS
#define C_BG                LCD_COLOR_BLACK
#define C_PLAYER            LCD_COLOR_CYAN
#define C_PLAYER_CD         LCD_COLOR_BLUE
#define C_FIREBALL_CORE     LCD_COLOR_YELLOW
#define C_FIREBALL_RIM      LCD_COLOR_RED
#define C_TEXT              LCD_COLOR_WHITE
#define C_READY             LCD_COLOR_GREEN
#define C_NOT_READY         LCD_COLOR_GRAY

// GYRO
#define GYRO_CTRL_REG1      0x20
#define GYRO_CTRL_REG4      0x23
#define GYRO_OUT_X_L        0x28
#define GYRO_OUT_Y_L        0x2A
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
DMA2D_HandleTypeDef hdma2d;
I2C_HandleTypeDef hi2c3;
LTDC_HandleTypeDef hltdc;
SPI_HandleTypeDef hspi5;
UART_HandleTypeDef huart1;
SDRAM_HandleTypeDef hsdram1;

/* USER CODE BEGIN PV */
static GameState_t currentState = STATE_MENU;
static Player_t player;
static Fireball_t balls[MAX_FIREBALLS];
static uint32_t frameCount = 0;
static int spawnRate = SPAWN_RATE_START;
/* Màn hình MENU/GAME OVER đã vẽ chưa. Trước đây dùng frameCount làm cờ
 * (0 / 9999) nên nếu người chơi chết đúng ở frame 9999 thì màn GAME OVER
 * không bao giờ được vẽ. */
static int screenDrawn = 0;
/* Trạng thái nút ở lần đọc trước + chống dội phím 30 ms. */
static GPIO_PinState btnPrev = GPIO_PIN_SET;
static uint32_t btnLastChangeTick = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI5_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_FMC_Init(void);
static void MX_I2C3_Init(void);

/* USER CODE BEGIN PFP */
static inline uint16_t LCD_W(void){ return BSP_LCD_GetXSize(); }
static inline uint16_t LCD_H(void){ return BSP_LCD_GetYSize(); }

static void Draw_Entity_Safe(float x, float y, uint16_t r, uint32_t color, int fill);
static void Game_Init(void);
static void Game_Update(void);
static void Game_Render(void);
static void Spawn_Fireball(void);
static float GetDistSq(float x1, float y1, float x2, float y2);

static void Gyro_Init_User(void);
static void Gyro_GetXY(float *x, float *y);
static void Gyro_WriteReg(uint8_t reg, uint8_t value);
static int16_t Gyro_ReadReg16(uint8_t regAddr);
static void Gyro_CS_Low(void)  { HAL_GPIO_WritePin(GYRO_CS_GPIO_Port, GYRO_CS_Pin, GPIO_PIN_RESET); }
static void Gyro_CS_High(void) { HAL_GPIO_WritePin(GYRO_CS_GPIO_Port, GYRO_CS_Pin, GPIO_PIN_SET); }
/* USER CODE END PFP */

/* USER CODE BEGIN 0 */

/* ================= 1) REDIRECT PRINTF (STRONG) ================= */
int _write(int file, char *ptr, int len)
{
    (void)file;
    if (len <= 0) return 0;
    HAL_UART_Transmit(&huart1, (uint8_t*)ptr, (uint16_t)len, 0xFFFF);
    while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TC) == RESET) {}
    return len;
}

/* ================= BUTTON ================= */
/* Trả về 1 đúng một lần cho mỗi lần nhấn (cạnh lên). Trước đây nút được đọc
 * theo mức: giữ nút lâu hơn 300 ms khi bắt đầu ván sẽ dùng FLASH ngay frame
 * đầu, và giữ nút ở màn GAME OVER sẽ bỏ qua MENU rồi vào ván mới luôn.
 * btnPrev khởi tạo = SET để lần nhấn đang giữ lúc khởi động không bị tính. */
static int Button_Pressed(void)
{
    GPIO_PinState now = HAL_GPIO_ReadPin(BTN_USER_GPIO_Port, BTN_USER_Pin);
    uint32_t tick = HAL_GetTick();
    if (now != btnPrev && (tick - btnLastChangeTick) >= 30U) {
        int pressed = (now == GPIO_PIN_SET && btnPrev == GPIO_PIN_RESET);
        btnPrev = now;
        btnLastChangeTick = tick;
        return pressed;
    }
    return 0;
}

/* ================= GRAPHICS ================= */
static void Draw_Entity_Safe(float fx, float fy, uint16_t r, uint32_t color, int fill)
{
    int cx = (int)fx;
    int cy = (int)fy;
    int w = (int)LCD_W();
    int h = (int)LCD_H();

    if (cx <= (int)r + SAFE_MARGIN || cy <= (int)r + SAFE_MARGIN ||
        cx >= w - (int)r - SAFE_MARGIN || cy >= h - (int)r - SAFE_MARGIN) {
        return;
    }

    BSP_LCD_SetTextColor(color);
    if (fill || r <= 2U) {
        BSP_LCD_FillCircle((uint16_t)cx, (uint16_t)cy, r);
    } else {
        BSP_LCD_FillCircle((uint16_t)cx, (uint16_t)cy, r);
        BSP_LCD_SetTextColor(C_BG);
        BSP_LCD_FillCircle((uint16_t)cx, (uint16_t)cy, (uint16_t)(r - 2U));
    }
}

/* ================= GAME LOGIC ================= */
static void Game_Init(void)
{
    uint32_t seed = HAL_GetTick() ^ ((uint32_t)(uint16_t)Gyro_ReadReg16(GYRO_OUT_X_L) << 16)
                                  ^ (uint32_t)(uint16_t)Gyro_ReadReg16(GYRO_OUT_Y_L);
    srand(seed ? seed : 1U);

    player.x = LCD_W() / 2.0f;
    player.y = LCD_H() / 2.0f;
    player.old_x = player.x; player.old_y = player.y;
    player.vx = 0; player.vy = 0;
    player.flash_timer = 0;
    player.score = 0;

    for(int i=0; i<MAX_FIREBALLS; i++) {
        balls[i].active = 0;
        balls[i].x = -100; balls[i].y = -100;
        balls[i].old_x = -100; balls[i].old_y = -100;
    }

    frameCount = 0;
    spawnRate = SPAWN_RATE_START;

    HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LED_RED_GPIO_Port, LED_RED_Pin, GPIO_PIN_RESET);

    printf(">> RESTART: Score reset to 0\r\n");
}

static void Game_Update(void)
{
    float gx, gy;
    Gyro_GetXY(&gx, &gy);
    if(fabsf(gx) < GYRO_DEADZONE) gx = 0;
    if(fabsf(gy) < GYRO_DEADZONE) gy = 0;

    player.vx = -gy * PLAYER_SPEED;
    player.vy =  gx * PLAYER_SPEED;

    // FLASH
    if (Button_Pressed()) {
        if (player.flash_timer == 0) {
            float len = sqrtf(player.vx*player.vx + player.vy*player.vy);
            if(len > 0.1f) {
                player.x += (player.vx / len) * FLASH_DIST;
                player.y += (player.vy / len) * FLASH_DIST;
            } else {
                player.y -= FLASH_DIST;
            }
            player.flash_timer = FLASH_COOLDOWN;
            HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_RESET);
            printf(">> FLASH USED!\r\n");
        }
    }

    if(player.flash_timer > 0) {
        player.flash_timer--;
        if(player.flash_timer == 0) {
            HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
            printf(">> FLASH READY!\r\n");
        }
    }

    // Move & Clamp
    player.x += player.vx;
    player.y += player.vy;
    int limit = PLAYER_R + SAFE_MARGIN + 2;
    if(player.x < limit) player.x = limit;
    if(player.x > (float)LCD_W() - limit) player.x = (float)LCD_W() - limit;
    if(player.y < limit) player.y = limit;
    if(player.y > (float)LCD_H() - limit) player.y = (float)LCD_H() - limit;

    // Fireballs: tăng độ khó sau mỗi 250 frame (không giảm ngay ở frame 0)
    if(frameCount > 0 && frameCount % 250 == 0 && spawnRate > SPAWN_RATE_MIN) spawnRate--;
    if(frameCount % (uint32_t)spawnRate == 0) Spawn_Fireball();

    float hitDistSq = (PLAYER_R + FIREBALL_R - 3) * (PLAYER_R + FIREBALL_R - 3);

    // Bước 1: Cập nhật vị trí và kiểm tra va chạm cho TOÀN BỘ cầu lửa trước khi cộng điểm
    for(int i=0; i<MAX_FIREBALLS; i++) {
        if(!balls[i].active) continue;

        balls[i].x += balls[i].vx;
        balls[i].y += balls[i].vy;

        if(GetDistSq(player.x, player.y, balls[i].x, balls[i].y) < hitDistSq) {
            currentState = STATE_GAMEOVER;
            screenDrawn = 0;
            HAL_GPIO_WritePin(LED_RED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);
            printf("!!! DEAD !!! Final Score: %lu\r\n", (unsigned long)player.score);
            return;
        }
    }

    // Bước 2: Chỉ khi người chơi sống sót qua frame này mới xử lý cầu lửa ra biên (+5 điểm)
    float deleteBound = FIREBALL_R + SAFE_MARGIN + 2.0f;
    for(int i=0; i<MAX_FIREBALLS; i++) {
        if(!balls[i].active) continue;

        if(balls[i].x < deleteBound || balls[i].x > (float)LCD_W() - deleteBound ||
           balls[i].y < deleteBound || balls[i].y > (float)LCD_H() - deleteBound) {
            Draw_Entity_Safe(balls[i].old_x, balls[i].old_y, FIREBALL_R, C_BG, 1);
            balls[i].active = 0;
            player.score += 5;
        }
    }

    if(frameCount > 0 && frameCount % 20 == 0) player.score++;

    // Print mỗi 1 giây (dùng số nguyên x10 để tương thích newlib-nano không cần _printf_float)
    if(frameCount % FPS_EST == 0) {
        int gx10 = (int)(gx * 10.0f), gy10 = (int)(gy * 10.0f);
        printf("Score: %lu | GyroX: %s%d.%d | GyroY: %s%d.%d\r\n", (unsigned long)player.score,
               gx10 < 0 ? "-" : "", abs(gx10) / 10, abs(gx10) % 10,
               gy10 < 0 ? "-" : "", abs(gy10) / 10, abs(gy10) % 10);
    }

    frameCount++;
}

static void Game_Render(void)
{
    // Pass 1: Xóa toàn bộ vị trí cũ trước để không xóa đè lên thực thể vừa vẽ ở vị trí mới
    Draw_Entity_Safe(player.old_x, player.old_y, PLAYER_R, C_BG, 1);
    for(int i=0; i<MAX_FIREBALLS; i++) {
        if(!balls[i].active) continue;
        Draw_Entity_Safe(balls[i].old_x, balls[i].old_y, FIREBALL_R, C_BG, 1);
    }

    // Pass 2: Vẽ toàn bộ cầu lửa và người chơi ở vị trí mới
    for(int i=0; i<MAX_FIREBALLS; i++) {
        if(!balls[i].active) continue;
        Draw_Entity_Safe(balls[i].x, balls[i].y, FIREBALL_R, C_FIREBALL_RIM, 1);
        Draw_Entity_Safe(balls[i].x, balls[i].y, FIREBALL_R-3, C_FIREBALL_CORE, 1);
        balls[i].old_x = balls[i].x;
        balls[i].old_y = balls[i].y;
    }

    uint32_t pc = (player.flash_timer > 0) ? C_PLAYER_CD : C_PLAYER;
    Draw_Entity_Safe(player.x, player.y, PLAYER_R, pc, 1);
    player.old_x = player.x;
    player.old_y = player.y;

    // Vẽ điểm ngay từ frame đầu tiên (frameCount == 1 sau Game_Update) và định kỳ mỗi 10 frame
    if(frameCount == 1 || frameCount % 10 == 0) {
        BSP_LCD_SetBackColor(C_BG);
        BSP_LCD_SetFont(&Font24);
        BSP_LCD_SetTextColor(C_TEXT);
        char scoreBuf[16];
        sprintf(scoreBuf, "%lu", (unsigned long)player.score);
        BSP_LCD_DisplayStringAt(0, 10, (uint8_t*)scoreBuf, CENTER_MODE);
    }
}

static void Spawn_Fireball(void)
{
    int id = -1;
    for(int i=0; i<MAX_FIREBALLS; i++) if(!balls[i].active) { id = i; break; }
    if(id == -1) return;

    int edge = rand() % 4;
    float sx=0, sy=0;
    float safeSpawn = FIREBALL_R + SAFE_MARGIN + 5.0f;

    int wSpan = (int)LCD_W() - (int)(2*safeSpawn);
    int hSpan = (int)LCD_H() - (int)(2*safeSpawn);
    if (wSpan <= 1 || hSpan <= 1) return;

    int rW = (int)safeSpawn + (rand() % wSpan);
    int rH = (int)safeSpawn + (rand() % hSpan);

    switch(edge) {
        case 0: sx = (float)rW; sy = safeSpawn; break;
        case 1: sx = (float)rW; sy = (float)LCD_H() - safeSpawn; break;
        case 2: sx = safeSpawn; sy = (float)rH; break;
        default:sx = (float)LCD_W() - safeSpawn; sy = (float)rH; break;
    }

    balls[id].x = sx; balls[id].y = sy;
    balls[id].old_x = sx; balls[id].old_y = sy;
    balls[id].active = 1;

    float dx = player.x - sx;
    float dy = player.y - sy;
    float dist = sqrtf(dx*dx + dy*dy);
    float speed = 3.0f + ((rand()%20)/10.0f);

    if(dist > 0.1f) {
        balls[id].vx = (dx/dist) * speed;
        balls[id].vy = (dy/dist) * speed;
    } else {
        balls[id].vx = 0; balls[id].vy = speed;
    }
}

static float GetDistSq(float x1, float y1, float x2, float y2) {
    return (x1-x2)*(x1-x2) + (y1-y2)*(y1-y2);
}

/* ================= GYRO DRIVER ================= */
static void Gyro_WriteReg(uint8_t reg, uint8_t value) {
    uint8_t data[2] = {reg, value};
    Gyro_CS_Low();
    (void)HAL_SPI_Transmit(&hspi5, data, 2, 10);
    Gyro_CS_High();
}
static int16_t Gyro_ReadReg16(uint8_t regAddr) {
    uint8_t tx[3] = { (uint8_t)(regAddr | 0x80U | 0x40U), 0U, 0U };
    uint8_t rx[3] = {0U, 0U, 0U};
    Gyro_CS_Low();
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(&hspi5, tx, rx, 3, 10);
    Gyro_CS_High();
    if (st != HAL_OK) {
        return 0;
    }
    return (int16_t)((uint16_t)rx[1] | ((uint16_t)rx[2] << 8));
}
static void Gyro_Init_User(void) {
    HAL_Delay(50);
    Gyro_WriteReg(GYRO_CTRL_REG1, 0x8F); /* Active mode, ODR=380/400 Hz, X/Y/Z enabled */
    Gyro_WriteReg(GYRO_CTRL_REG4, 0x90); /* BDU=1 (chống xé byte cao/thấp), ±500 dps */
}
static void Gyro_GetXY(float *x, float *y) {
    uint8_t tx[5] = { (uint8_t)(GYRO_OUT_X_L | 0x80U | 0x40U), 0U, 0U, 0U, 0U };
    uint8_t rx[5] = {0U, 0U, 0U, 0U, 0U};
    Gyro_CS_Low();
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(&hspi5, tx, rx, 5, 10);
    Gyro_CS_High();
    if (st != HAL_OK) {
        *x = 0.0f;
        *y = 0.0f;
        return;
    }
    int16_t raw_x = (int16_t)((uint16_t)rx[1] | ((uint16_t)rx[2] << 8));
    int16_t raw_y = (int16_t)((uint16_t)rx[3] | ((uint16_t)rx[4] << 8));
    *x = (float)raw_x * 0.0175f;
    *y = (float)raw_y * 0.0175f;
}
/* USER CODE END 0 */

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();

  /* UART init trước rồi mới setvbuf */
  MX_USART1_UART_Init();
  setvbuf(stdout, NULL, _IONBF, 0);

  printf("\r\n\r\n=== UART FORCE INIT SUCCESS ===\r\n");
  printf("If you see this, terminal works!\r\n");

  MX_I2C3_Init();

  /* BSP_LCD_Init() tự khởi tạo SDRAM Bank 2 (PB5/PB6) và SPI5 (Mode 0) */
  BSP_LCD_Init();
  BSP_LCD_LayerDefaultInit(0, FB_ADDR);
  BSP_LCD_SelectLayer(0);
  BSP_LCD_DisplayOn();
  BSP_LCD_Clear(C_BG);

  /* Khởi tạo hspi5 đồng bộ cấu hình Mode 0 với SPI5 dùng chung LCD/Gyro */
  MX_SPI5_Init();
  Gyro_Init_User();
  srand(HAL_GetTick());

  currentState = STATE_MENU;

  while (1)
  {
      if (currentState == STATE_MENU) {
          if (!screenDrawn) {
              BSP_LCD_Clear(C_BG);
              BSP_LCD_SetBackColor(C_BG);

              BSP_LCD_SetTextColor(LCD_COLOR_ORANGE);
              BSP_LCD_SetFont(&Font24);
              BSP_LCD_DisplayStringAt(0, 80, (uint8_t*)"GYRO DODGE", CENTER_MODE);

              BSP_LCD_SetTextColor(C_TEXT);
              BSP_LCD_SetFont(&Font16);
              BSP_LCD_DisplayStringAt(0, 130, (uint8_t*)"Survive the Fire!", CENTER_MODE);

              BSP_LCD_SetTextColor(LCD_COLOR_GREEN);
              BSP_LCD_DisplayStringAt(0, 200, (uint8_t*)"PRESS BUTTON", CENTER_MODE);

              printf("Status: In Menu\r\n");
              screenDrawn = 1;
          }

          if (Button_Pressed()) {
              Game_Init();
              BSP_LCD_Clear(C_BG);
              currentState = STATE_PLAYING;
          }
          HAL_Delay(10);   // nhịp quét nút ~ chống dội
      }
      else if (currentState == STATE_PLAYING) {
          uint32_t start = HAL_GetTick();
          Game_Update();
          if (currentState == STATE_PLAYING) {
              Game_Render();
          }

          uint32_t dt = HAL_GetTick() - start;
          if(dt < 20) HAL_Delay(20 - dt);
      }
      else if (currentState == STATE_GAMEOVER) {
          if (!screenDrawn) {
              BSP_LCD_SetBackColor(C_BG);
              BSP_LCD_SetTextColor(LCD_COLOR_RED);
              BSP_LCD_SetFont(&Font24);
              BSP_LCD_DisplayStringAt(0, 100, (uint8_t*)"GAME OVER", CENTER_MODE);

              char scoreBuf[32];
              sprintf(scoreBuf, "Score: %lu", (unsigned long)player.score);
              BSP_LCD_SetTextColor(C_TEXT);
              BSP_LCD_SetFont(&Font20);
              BSP_LCD_DisplayStringAt(0, 140, (uint8_t*)scoreBuf, CENTER_MODE);

              BSP_LCD_SetFont(&Font16);
              BSP_LCD_DisplayStringAt(0, 220, (uint8_t*)"Press Button to Retry", CENTER_MODE);

              printf("Status: Game Over. Final Score: %lu\r\n", (unsigned long)player.score);
              screenDrawn = 1;
          }

          if (Button_Pressed()) {
              currentState = STATE_MENU;
              screenDrawn = 0;
          }
          HAL_Delay(10);
      }
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 360;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

  if (HAL_PWREx_EnableOverDrive() != HAL_OK) Error_Handler();

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) Error_Handler();

  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
  PeriphClkInitStruct.PLLSAI.PLLSAIN = 192;
  PeriphClkInitStruct.PLLSAI.PLLSAIR = 4;
  PeriphClkInitStruct.PLLSAIDivR = RCC_PLLSAIDIVR_8;
  HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct);
}

void Error_Handler(void) { __disable_irq(); while (1) {}}

static void MX_I2C3_Init(void) {
  hi2c3.Instance = I2C3; hi2c3.Init.ClockSpeed = 100000; hi2c3.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c3.Init.OwnAddress1 = 0; hi2c3.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c3.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE; hi2c3.Init.OwnAddress2 = 0;
  HAL_I2C_Init(&hi2c3);
}

/* ================= UART FORCE CONFIG (PA9/PA10) ================= */
static void MX_USART1_UART_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_USART1_CLK_ENABLE();

  /* FORCE RESET + CLEAN STATE */
  __HAL_RCC_USART1_FORCE_RESET();
  HAL_Delay(2);
  __HAL_RCC_USART1_RELEASE_RESET();
  HAL_Delay(2);

  GPIO_InitStruct.Pin = GPIO_PIN_9 | GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;

  HAL_UART_DeInit(&huart1);
  if (HAL_UART_Init(&huart1) != HAL_OK) {
    Error_Handler();
  }

  __HAL_UART_ENABLE(&huart1);

  /* RAW TEST (không qua printf) */
  const char *m = "\r\n[UART1] FORCE INIT OK\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t*)m, strlen(m), 0xFFFF);
  while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TC) == RESET) {}
}

static void MX_SPI5_Init(void) {
  hspi5.Instance = SPI5;
  hspi5.Init.Mode = SPI_MODE_MASTER;
  hspi5.Init.Direction = SPI_DIRECTION_2LINES;
  hspi5.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi5.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi5.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi5.Init.NSS = SPI_NSS_SOFT;
  hspi5.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi5.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi5.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi5.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi5.Init.CRCPolynomial = 7;
  if (HAL_SPI_Init(&hspi5) != HAL_OK) {
    Error_Handler();
  }
}

static void __attribute__((unused)) MX_FMC_Init(void) {
  FMC_SDRAM_TimingTypeDef SdramTiming = {0};
  hsdram1.Instance = FMC_SDRAM_DEVICE;
  hsdram1.Init.SDBank = FMC_SDRAM_BANK2; hsdram1.Init.ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_8;
  hsdram1.Init.RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_12; hsdram1.Init.MemoryDataWidth = FMC_SDRAM_MEM_BUS_WIDTH_16;
  hsdram1.Init.InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4; hsdram1.Init.CASLatency = FMC_SDRAM_CAS_LATENCY_3;
  hsdram1.Init.WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE; hsdram1.Init.SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_2;
  hsdram1.Init.ReadBurst = FMC_SDRAM_RBURST_ENABLE; hsdram1.Init.ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_1;
  SdramTiming.LoadToActiveDelay = 2; SdramTiming.ExitSelfRefreshDelay = 7; SdramTiming.SelfRefreshTime = 4;
  SdramTiming.RowCycleDelay = 7; SdramTiming.WriteRecoveryTime = 2; SdramTiming.RPDelay = 2; SdramTiming.RCDDelay = 2;
  if (HAL_SDRAM_Init(&hsdram1, &SdramTiming) != HAL_OK) {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void) {
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  __HAL_RCC_GPIOF_CLK_ENABLE(); __HAL_RCC_GPIOH_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE(); __HAL_RCC_GPIOD_CLK_ENABLE();

  HAL_GPIO_WritePin(GYRO_CS_GPIO_Port, GYRO_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(GPIOG, LED_GREEN_Pin|LED_RED_Pin, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = GYRO_CS_Pin; GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL; GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GYRO_CS_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = BTN_USER_Pin; GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL; HAL_GPIO_Init(BTN_USER_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LED_GREEN_Pin|LED_RED_Pin; GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL; GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOG, &GPIO_InitStruct);
}
