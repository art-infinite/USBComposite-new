/* Microphone / line-in to USB audio, using HAL ADC + DMA directly
 * (ported from the Maple-core STM32ADC library version).
 *
 * PA0 = left channel (ADC1_IN0), PA1 = right channel (ADC1_IN1).
 * ADC1 runs in continuous scan mode with circular DMA into buffer[2].
 */
#include <USBComposite.h>

int audio_left_pin = PA0;
int audio_right_pin = PA1;

uint16_t buffer[2];
uint8 buf[2];
unsigned long last_audio_read_ms;

int sample_rate = 24000;

USBCompositeSerial CompositeSerial;
USBAUDIO AUDIO;

static ADC_HandleTypeDef hadc;
static DMA_HandleTypeDef hdma;

static void adc_dma_init(void) {
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_ADC1_CLK_ENABLE();
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* ADC clock must be <= 14 MHz: 72 MHz / 6 = 12 MHz */
  __HAL_RCC_ADC_CONFIG(RCC_ADCPCLK2_DIV6);

  gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &gpio);

  hadc.Instance = ADC1;
  hadc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc.Init.ScanConvMode = ADC_SCAN_ENABLE;
  hadc.Init.ContinuousConvMode = ENABLE;
  hadc.Init.NbrOfConversion = 2;
  hadc.Init.DiscontinuousConvMode = DISABLE;
  hadc.Init.NbrOfDiscConversion = 0;
  hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  HAL_ADC_Init(&hadc);

  ADC_ChannelConfTypeDef chan = {0};
  chan.Channel = ADC_CHANNEL_0;
  chan.Rank = 1;
  chan.SamplingTime = ADC_SAMPLETIME_1CYCLE_5;
  HAL_ADC_ConfigChannel(&hadc, &chan);
  chan.Channel = ADC_CHANNEL_1;
  chan.Rank = 2;
  HAL_ADC_ConfigChannel(&hadc, &chan);

  /* ADC1 regular conversions use DMA1 channel 1 */
  hdma.Instance = DMA1_Channel1;
  hdma.Init.Direction = DMA_PERIPH_TO_MEMORY;
  hdma.Init.PeriphInc = DMA_PINC_DISABLE;
  hdma.Init.MemInc = DMA_MINC_ENABLE;
  hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
  hdma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
  hdma.Init.Mode = DMA_CIRCULAR;
  hdma.Init.Priority = DMA_PRIORITY_HIGH;
  HAL_DMA_Init(&hdma);
  __HAL_LINKDMA(&hadc, DMA_Handle, hdma);

  HAL_ADCEx_Calibration_Start(&hadc);
  HAL_ADC_Start_DMA(&hadc, (uint32_t*)buffer, 2);
}

void setup()
{
  adc_dma_init();

  AUDIO.begin(CompositeSerial, MIC_STEREO | AUDIO_CLASS_1, sample_rate);

  last_audio_read_ms = micros();
}

void loop()
{
  unsigned long current_micros = micros();
  unsigned long elapsed = current_micros - last_audio_read_ms;

  if (elapsed >= AUDIO.getSamplePeriod())
  {
    for (int i = 0; i < 2; i++)
    {
      /* scale 12-bit ADC down to the 8-bit samples this demo sends */
      buf[i] = buffer[i] >> 4;
    }

    while (!AUDIO.write(buf, 2));

    last_audio_read_ms = current_micros;
  }

  /* Echo characters input to serial */
  if (CompositeSerial.available())
  {
    char ch = CompositeSerial.read();
    CompositeSerial.println(ch);
  }
}