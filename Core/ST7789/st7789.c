#include "st7789.h"

#ifdef USE_DMA
#include <string.h>
static const uint16_t DMA_MIN_SIZE = 16U;

/* Nine scan rows let an 18-pixel status line complete in two DMA transfers.
 * The buffer remains far smaller than a full frame and works for every
 * supported panel width.
 */
#define ST7789_DMA_ROWS          9U
#define ST7789_ASYNC_QUEUE_N     4U
#define ST7789_TEXT_CACHE_N      16U

static uint8_t disp_buf[ST7789_WIDTH * ST7789_DMA_ROWS * 2U];

typedef enum
{
	ST7789_JOB_TEXT = 0,
	ST7789_JOB_FILL = 1,
} St7789JobType_t;

typedef struct
{
	St7789JobType_t type;
	uint16_t cursor_x;
	uint16_t cursor_y;
	uint16_t color;
	uint16_t bgcolor;
	uint8_t font_width;
	uint8_t font_height;
	const uint16_t *font_data;
	uint16_t progress;
	uint16_t width;
	uint8_t text_length;
	char text[ST7789_TEXT_MAX];
} St7789Job_t;

/** Last accepted text for one coordinate; used to suppress unchanged fields. */
typedef struct
{
	uint8_t valid;
	uint16_t x;
	uint16_t y;
	uint16_t width;
	uint16_t color;
	uint16_t bgcolor;
	uint8_t font_width;
	uint8_t font_height;
	const uint16_t *font_data;
	char text[ST7789_TEXT_MAX];
} St7789TextCache_t;

typedef struct
{
	St7789Job_t jobs[ST7789_ASYNC_QUEUE_N];
	uint8_t head;
	uint8_t count;
	volatile uint8_t dma_active;
	volatile uint8_t dma_done;
	volatile uint8_t dma_error;
	uint32_t error_count;
	uint8_t cache_replace_index;
	St7789TextCache_t text_cache[ST7789_TEXT_CACHE_N];
} St7789AsyncState_t;

static St7789AsyncState_t g_st7789_async;
#endif

/**
 * @brief Write command to ST7789 controller
 * @param cmd -> command to write
 * @return none
 */
static void ST7789_WriteCommand(uint8_t cmd)
{
	ST7789_Select();
	ST7789_DC_Clr();
	HAL_SPI_Transmit(&ST7789_SPI_PORT, &cmd, sizeof(cmd), HAL_MAX_DELAY);
	ST7789_UnSelect();
}

/**
 * @brief Write data to ST7789 controller
 * @param buff -> pointer of data buffer
 * @param buff_size -> size of the data buffer
 * @return none
 */
static void ST7789_WriteData(uint8_t *buff, size_t buff_size)
{
	ST7789_Select();
	ST7789_DC_Set();

	// split data in small chunks because HAL can't send more than 64K at once

	while (buff_size > 0) {
		uint16_t chunk_size = buff_size > 65535 ? 65535 : buff_size;
		#ifdef USE_DMA
			if (DMA_MIN_SIZE <= buff_size)
			{
				HAL_SPI_Transmit_DMA(&ST7789_SPI_PORT, buff, chunk_size);
				while (ST7789_SPI_PORT.hdmatx->State != HAL_DMA_STATE_READY)
				{}
			}
			else
				HAL_SPI_Transmit(&ST7789_SPI_PORT, buff, chunk_size, HAL_MAX_DELAY);
		#else
			HAL_SPI_Transmit(&ST7789_SPI_PORT, buff, chunk_size, HAL_MAX_DELAY);
		#endif
		buff += chunk_size;
		buff_size -= chunk_size;
	}

	ST7789_UnSelect();
}
/**
 * @brief Write data to ST7789 controller, simplify for 8bit data.
 * data -> data to write
 * @return none
 */
static void ST7789_WriteSmallData(uint8_t data)
{
	ST7789_Select();
	ST7789_DC_Set();
	HAL_SPI_Transmit(&ST7789_SPI_PORT, &data, sizeof(data), HAL_MAX_DELAY);
	ST7789_UnSelect();
}

/**
 * @brief Set the rotation direction of the display
 * @param m -> rotation parameter(please refer it in st7789.h)
 * @return none
 */
void ST7789_SetRotation(uint8_t m)
{
	ST7789_WriteCommand(ST7789_MADCTL);	// MADCTL
	switch (m) {
	case 0:
		ST7789_WriteSmallData(ST7789_MADCTL_MX | ST7789_MADCTL_MY | ST7789_MADCTL_RGB);
		break;
	case 1:
		ST7789_WriteSmallData(ST7789_MADCTL_MY | ST7789_MADCTL_MV | ST7789_MADCTL_RGB);
		break;
	case 2:
		ST7789_WriteSmallData(ST7789_MADCTL_RGB);
		break;
	case 3:
		ST7789_WriteSmallData(ST7789_MADCTL_MX | ST7789_MADCTL_MV | ST7789_MADCTL_RGB);
		break;
	default:
		break;
	}
}

/**
 * @brief Set address of DisplayWindow
 * @param xi&yi -> coordinates of window
 * @return none
 */
static void ST7789_SetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
	ST7789_Select();
	uint16_t x_start = x0 + X_SHIFT, x_end = x1 + X_SHIFT;
	uint16_t y_start = y0 + Y_SHIFT, y_end = y1 + Y_SHIFT;
	
	/* Column Address set */
	ST7789_WriteCommand(ST7789_CASET); 
	{
		uint8_t data[] = {x_start >> 8, x_start & 0xFF, x_end >> 8, x_end & 0xFF};
		ST7789_WriteData(data, sizeof(data));
	}

	/* Row Address set */
	ST7789_WriteCommand(ST7789_RASET);
	{
		uint8_t data[] = {y_start >> 8, y_start & 0xFF, y_end >> 8, y_end & 0xFF};
		ST7789_WriteData(data, sizeof(data));
	}
	/* Write to RAM */
	ST7789_WriteCommand(ST7789_RAMWR);
	ST7789_UnSelect();
}

#ifdef USE_DMA
/** Remove the completed or failed job at the queue head. */
static void ST7789_PopJob(void)
{
	if (g_st7789_async.count != 0U) {
		g_st7789_async.head = (uint8_t)((g_st7789_async.head + 1U) % ST7789_ASYNC_QUEUE_N);
		g_st7789_async.count--;
	}
}

/** Launch one pixel payload; completion is reported by the HAL SPI callback. */
static HAL_StatusTypeDef ST7789_StartDma(uint8_t *data, uint16_t size)
{
	HAL_StatusTypeDef status;

	if ((data == NULL) || (size == 0U) || (g_st7789_async.dma_active != 0U)) {
		return HAL_ERROR;
	}

	ST7789_Select();
	ST7789_DC_Set();
	g_st7789_async.dma_active = 1U;
	status = HAL_SPI_Transmit_DMA(&ST7789_SPI_PORT, data, size);
	if (status != HAL_OK) {
		g_st7789_async.dma_active = 0U;
		ST7789_UnSelect();
	}
	return status;
}

/** Invalidate retained text state after a full fill or an SPI failure. */
static void ST7789_InvalidateTextCache(void)
{
	memset(g_st7789_async.text_cache, 0, sizeof(g_st7789_async.text_cache));
	g_st7789_async.cache_replace_index = 0U;
}

/** A text field is identified by its origin and font, not by its old width. */
static uint8_t ST7789_TextKeyMatches(uint16_t x,
									uint16_t y,
									uint8_t font_width,
									uint8_t font_height,
									const uint16_t *font_data,
									uint16_t other_x,
									uint16_t other_y,
									uint8_t other_font_width,
									uint8_t other_font_height,
									const uint16_t *other_font_data)
{
	return ((x == other_x) &&
			(y == other_y) &&
			(font_width == other_font_width) &&
			(font_height == other_font_height) &&
			(font_data == other_font_data)) ? 1U : 0U;
}

/** Copy one clipped line and always terminate the retained string. */
static uint8_t ST7789_CopyText(char *destination,
								const char *source,
								uint16_t max_chars)
{
	uint16_t length = 0U;
	uint16_t limit = max_chars;

	if (limit >= ST7789_TEXT_MAX) {
		limit = ST7789_TEXT_MAX - 1U;
	}
	while ((length < limit) && (source[length] != '\0')) {
		destination[length] = source[length];
		length++;
	}
	destination[length] = '\0';
	return (uint8_t)length;
}

/** Find retained desired state for one text coordinate. */
static St7789TextCache_t *ST7789_FindTextCache(uint16_t x,
												uint16_t y,
												FontDef font)
{
	uint8_t index;

	for (index = 0U; index < ST7789_TEXT_CACHE_N; index++) {
		St7789TextCache_t *cache = &g_st7789_async.text_cache[index];
		if ((cache->valid != 0U) &&
			(ST7789_TextKeyMatches(x,
								 y,
								 font.width,
								 font.height,
								 font.data,
								 cache->x,
								 cache->y,
								 cache->font_width,
								 cache->font_height,
								 cache->font_data) != 0U)) {
			return cache;
		}
	}
	return NULL;
}

/** Store the latest accepted field so unchanged calls consume no SPI time. */
static void ST7789_UpdateTextCache(uint16_t x,
									uint16_t y,
									uint16_t width,
									const char *text,
									FontDef font,
									uint16_t color,
									uint16_t bgcolor)
{
	St7789TextCache_t *cache = ST7789_FindTextCache(x, y, font);
	uint8_t index;

	if (cache == NULL) {
		for (index = 0U; index < ST7789_TEXT_CACHE_N; index++) {
			if (g_st7789_async.text_cache[index].valid == 0U) {
				cache = &g_st7789_async.text_cache[index];
				break;
			}
		}
	}
	if (cache == NULL) {
		cache = &g_st7789_async.text_cache[g_st7789_async.cache_replace_index];
		g_st7789_async.cache_replace_index =
			(uint8_t)((g_st7789_async.cache_replace_index + 1U) % ST7789_TEXT_CACHE_N);
	}

	memset(cache, 0, sizeof(*cache));
	cache->valid = 1U;
	cache->x = x;
	cache->y = y;
	cache->width = width;
	cache->color = color;
	cache->bgcolor = bgcolor;
	cache->font_width = font.width;
	cache->font_height = font.height;
	cache->font_data = font.data;
	(void)ST7789_CopyText(cache->text, text, ST7789_TEXT_MAX - 1U);
}

/** Return an updateable queued job for the same field, excluding an active strip. */
static St7789Job_t *ST7789_FindPendingTextJob(uint16_t x,
												 uint16_t y,
												 FontDef font)
{
	uint8_t offset;

	for (offset = 0U; offset < g_st7789_async.count; offset++) {
		const uint8_t index =
			(uint8_t)((g_st7789_async.head + offset) % ST7789_ASYNC_QUEUE_N);
		St7789Job_t *job = &g_st7789_async.jobs[index];

		if ((job->type != ST7789_JOB_TEXT) ||
			(ST7789_TextKeyMatches(x,
								 y,
								 font.width,
								 font.height,
								 font.data,
								 job->cursor_x,
								 job->cursor_y,
								 job->font_width,
								 job->font_height,
								 job->font_data) == 0U)) {
			continue;
		}
		if ((offset == 0U) &&
			((g_st7789_async.dma_active != 0U) ||
			 (g_st7789_async.dma_done != 0U) ||
			 (job->progress != 0U))) {
			continue;
		}
		return job;
	}
	return NULL;
}

/** Populate a text job from a normalized single-line request. */
static void ST7789_ConfigureTextJob(St7789Job_t *job,
									 uint16_t x,
									 uint16_t y,
									 uint16_t width,
									 const char *text,
									 uint8_t text_length,
									 FontDef font,
									 uint16_t color,
									 uint16_t bgcolor)
{
	memset(job, 0, sizeof(*job));
	job->type = ST7789_JOB_TEXT;
	job->cursor_x = x;
	job->cursor_y = y;
	job->width = width;
	job->color = color;
	job->bgcolor = bgcolor;
	job->font_width = font.width;
	job->font_height = font.height;
	job->font_data = font.data;
	job->text_length = text_length;
	memcpy(job->text, text, (size_t)text_length + 1U);
}

/** Render a full-width strip of one text field into the DMA payload. */
static uint16_t ST7789_PrepareTextRows(const St7789Job_t *job, uint16_t rows)
{
	uint16_t row;
	uint16_t data_index = 0U;

	if ((job == NULL) || (rows == 0U) ||
		(((size_t)job->width * (size_t)rows * 2U) > sizeof(disp_buf))) {
		return 0U;
	}

	for (row = 0U; row < rows; row++) {
		const uint16_t font_row = (uint16_t)(job->progress + row);
		uint16_t column;
		uint8_t character_index = 0U;
		uint8_t glyph_column = 0U;

		for (column = 0U; column < job->width; column++) {
			uint16_t pixel = job->bgcolor;

			if (character_index < job->text_length) {
				char character = job->text[character_index];
				uint32_t bits;

				if ((character < 32) || (character > 126)) {
					character = '?';
				}
				bits = job->font_data[(uint32_t)(character - 32) *
									  job->font_height + font_row];
				if (((bits << glyph_column) & 0x8000U) != 0U) {
					pixel = job->color;
				}
			}

			disp_buf[data_index++] = (uint8_t)(pixel >> 8);
			disp_buf[data_index++] = (uint8_t)(pixel & 0xFFU);
			glyph_column++;
			if (glyph_column >= job->font_width) {
				glyph_column = 0U;
				character_index++;
			}
		}
	}
	return data_index;
}

HAL_StatusTypeDef ST7789_QueueFillColor(uint16_t color)
{
	St7789Job_t *job;
	uint8_t slot;

	if (g_st7789_async.count >= ST7789_ASYNC_QUEUE_N) {
		return HAL_BUSY;
	}

	slot = (uint8_t)((g_st7789_async.head + g_st7789_async.count) % ST7789_ASYNC_QUEUE_N);
	job = &g_st7789_async.jobs[slot];
	memset(job, 0, sizeof(*job));
	job->type = ST7789_JOB_FILL;
	job->color = color;
	g_st7789_async.count++;
	ST7789_InvalidateTextCache();
	return HAL_OK;
}

HAL_StatusTypeDef ST7789_QueueString(uint16_t x,
									uint16_t y,
									const char *str,
									FontDef font,
									uint16_t color,
									uint16_t bgcolor)
{
	size_t character_count;
	uint16_t available_width;
	uint16_t width;

	if ((str == NULL) || (font.data == NULL) || (font.width == 0U) || (font.height == 0U) ||
		(x >= ST7789_WIDTH) || (y >= ST7789_HEIGHT)) {
		return HAL_ERROR;
	}

	available_width = (uint16_t)(ST7789_WIDTH - x);
	character_count = strlen(str);
	if (character_count > (size_t)(available_width / font.width)) {
		character_count = available_width / font.width;
	}
	if (character_count >= ST7789_TEXT_MAX) {
		character_count = ST7789_TEXT_MAX - 1U;
	}
	if (character_count == 0U) {
		return HAL_OK;
	}
	width = (uint16_t)(character_count * font.width);
	return ST7789_QueueTextArea(x, y, width, str, font, color, bgcolor);
}

HAL_StatusTypeDef ST7789_QueueTextArea(uint16_t x,
									  uint16_t y,
									  uint16_t width,
									  const char *str,
									  FontDef font,
									  uint16_t color,
									  uint16_t bgcolor)
{
	char normalized_text[ST7789_TEXT_MAX];
	uint8_t text_length;
	uint16_t max_chars;
	St7789TextCache_t *cache;
	St7789Job_t *job;
	uint8_t slot;

	if ((str == NULL) || (font.data == NULL) ||
		(font.width == 0U) || (font.height == 0U) ||
		(width == 0U) || (x >= ST7789_WIDTH) || (y >= ST7789_HEIGHT) ||
		((uint32_t)y + font.height > ST7789_HEIGHT)) {
		return HAL_ERROR;
	}
	if ((uint32_t)x + width > ST7789_WIDTH) {
		width = (uint16_t)(ST7789_WIDTH - x);
	}

	max_chars = (uint16_t)(width / font.width);
	text_length = ST7789_CopyText(normalized_text, str, max_chars);
	cache = ST7789_FindTextCache(x, y, font);
	if ((cache != NULL) &&
		(cache->width == width) &&
		(cache->color == color) &&
		(cache->bgcolor == bgcolor) &&
		(strcmp(cache->text, normalized_text) == 0)) {
		return HAL_OK;
	}

	job = ST7789_FindPendingTextJob(x, y, font);
	if (job == NULL) {
		if (g_st7789_async.count >= ST7789_ASYNC_QUEUE_N) {
			return HAL_BUSY;
		}
		slot = (uint8_t)((g_st7789_async.head + g_st7789_async.count) %
						 ST7789_ASYNC_QUEUE_N);
		job = &g_st7789_async.jobs[slot];
		g_st7789_async.count++;
	}

	ST7789_ConfigureTextJob(job,
							x,
							y,
							width,
							normalized_text,
							text_length,
							font,
							color,
							bgcolor);
	ST7789_UpdateTextCache(x,
						 y,
						 width,
						 normalized_text,
						 font,
						 color,
						 bgcolor);
	return HAL_OK;
}

void ST7789_Process(void)
{
	if (g_st7789_async.dma_active != 0U) {
		return;
	}
	if (g_st7789_async.dma_error != 0U) {
		g_st7789_async.dma_error = 0U;
		g_st7789_async.error_count++;
		ST7789_InvalidateTextCache();
		ST7789_PopJob();
	}
	if (g_st7789_async.dma_done != 0U) {
		g_st7789_async.dma_done = 0U;
	}

	while (g_st7789_async.count != 0U) {
		St7789Job_t *job = &g_st7789_async.jobs[g_st7789_async.head];

		if (job->type == ST7789_JOB_FILL) {
			uint16_t rows;
			uint16_t bytes;
			uint16_t index;

			if (job->progress >= ST7789_HEIGHT) {
				ST7789_PopJob();
				continue;
			}
			rows = (uint16_t)(ST7789_HEIGHT - job->progress);
			if (rows > ST7789_DMA_ROWS) {
				rows = ST7789_DMA_ROWS;
			}
			bytes = (uint16_t)(ST7789_WIDTH * rows * 2U);
			for (index = 0U; index < bytes; index += 2U) {
				disp_buf[index] = (uint8_t)(job->color >> 8);
				disp_buf[index + 1U] = (uint8_t)(job->color & 0xFFU);
			}
			ST7789_SetAddressWindow(0U,
									job->progress,
									ST7789_WIDTH - 1U,
									(uint16_t)(job->progress + rows - 1U));
			if (ST7789_StartDma(disp_buf, bytes) != HAL_OK) {
				g_st7789_async.error_count++;
				ST7789_InvalidateTextCache();
				ST7789_PopJob();
				continue;
			}
			job->progress = (uint16_t)(job->progress + rows);
			return;
		}

		if (job->type == ST7789_JOB_TEXT) {
			uint16_t rows;
			uint16_t bytes;

			if (job->progress >= job->font_height) {
				ST7789_PopJob();
				continue;
			}
			rows = (uint16_t)(job->font_height - job->progress);
			if (rows > ST7789_DMA_ROWS) {
				rows = ST7789_DMA_ROWS;
			}
			bytes = ST7789_PrepareTextRows(job, rows);
			if (bytes == 0U) {
				g_st7789_async.error_count++;
				ST7789_InvalidateTextCache();
				ST7789_PopJob();
				continue;
			}
			ST7789_SetAddressWindow(job->cursor_x,
									(uint16_t)(job->cursor_y + job->progress),
									(uint16_t)(job->cursor_x + job->width - 1U),
									(uint16_t)(job->cursor_y + job->progress + rows - 1U));
			if (ST7789_StartDma(disp_buf, bytes) != HAL_OK) {
				g_st7789_async.error_count++;
				ST7789_InvalidateTextCache();
				ST7789_PopJob();
				continue;
			}
			job->progress = (uint16_t)(job->progress + rows);
			return;
		}

		g_st7789_async.error_count++;
		ST7789_InvalidateTextCache();
		ST7789_PopJob();
	}
}

uint8_t ST7789_IsBusy(void)
{
	return ((g_st7789_async.count != 0U) ||
			(g_st7789_async.dma_active != 0U) ||
			(g_st7789_async.dma_done != 0U)) ? 1U : 0U;
}

HAL_StatusTypeDef ST7789_Flush(uint32_t timeout_ms)
{
	const uint32_t started_at = HAL_GetTick();

	while (ST7789_IsBusy() != 0U) {
		ST7789_Process();
		if ((uint32_t)(HAL_GetTick() - started_at) >= timeout_ms) {
			return HAL_TIMEOUT;
		}
	}
	return HAL_OK;
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
	if ((hspi == &ST7789_SPI_PORT) && (g_st7789_async.dma_active != 0U)) {
		ST7789_UnSelect();
		g_st7789_async.dma_active = 0U;
		g_st7789_async.dma_done = 1U;
	}
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
	if ((hspi == &ST7789_SPI_PORT) && (g_st7789_async.dma_active != 0U)) {
		ST7789_UnSelect();
		g_st7789_async.dma_active = 0U;
		g_st7789_async.dma_error = 1U;
	}
}
#endif

/**
 * @brief Initialize ST7789 controller
 * @param none
 * @return none
 */
void ST7789_Init(void)
{
	#ifdef USE_DMA
		memset(disp_buf, 0, sizeof(disp_buf));
		memset(&g_st7789_async, 0, sizeof(g_st7789_async));
	#endif
	HAL_Delay(10);
    ST7789_RST_Clr();
    HAL_Delay(10);
    ST7789_RST_Set();
    HAL_Delay(20);

    ST7789_WriteCommand(ST7789_COLMOD);		//	Set color mode
    ST7789_WriteSmallData(ST7789_COLOR_MODE_16bit);
  	ST7789_WriteCommand(0xB2);				//	Porch control
	{
		uint8_t data[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
		ST7789_WriteData(data, sizeof(data));
	}
	ST7789_SetRotation(ST7789_ROTATION);	//	MADCTL (Display Rotation)
	
	/* Internal LCD Voltage generator settings */
    ST7789_WriteCommand(0XB7);				//	Gate Control
    ST7789_WriteSmallData(0x35);			//	Default value
    ST7789_WriteCommand(0xBB);				//	VCOM setting
    ST7789_WriteSmallData(0x19);			//	0.725v (default 0.75v for 0x20)
    ST7789_WriteCommand(0xC0);				//	LCMCTRL	
    ST7789_WriteSmallData (0x2C);			//	Default value
    ST7789_WriteCommand (0xC2);				//	VDV and VRH command Enable
    ST7789_WriteSmallData (0x01);			//	Default value
    ST7789_WriteCommand (0xC3);				//	VRH set
    ST7789_WriteSmallData (0x12);			//	+-4.45v (defalut +-4.1v for 0x0B)
    ST7789_WriteCommand (0xC4);				//	VDV set
    ST7789_WriteSmallData (0x20);			//	Default value
    ST7789_WriteCommand (0xC6);				//	Frame rate control in normal mode
    ST7789_WriteSmallData (0x0F);			//	Default value (60HZ)
    ST7789_WriteCommand (0xD0);				//	Power control
    ST7789_WriteSmallData (0xA4);			//	Default value
    ST7789_WriteSmallData (0xA1);			//	Default value
	/**************** Division line ****************/

	ST7789_WriteCommand(0xE0);
	{
		uint8_t data[] = {0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23};
		ST7789_WriteData(data, sizeof(data));
	}

    ST7789_WriteCommand(0xE1);
	{
		uint8_t data[] = {0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23};
		ST7789_WriteData(data, sizeof(data));
    }
    ST7789_WriteCommand (ST7789_INVON);		//	Inversion ON
	ST7789_WriteCommand (ST7789_SLPOUT);	//	Out of sleep mode
  	ST7789_WriteCommand (ST7789_NORON);		//	Normal Display on
  	ST7789_WriteCommand (ST7789_DISPON);	//	Main screen turned on	

	HAL_Delay(50);
	ST7789_Fill_Color(BLACK);				//	Fill with Black.
}

/**
 * @brief Fill the DisplayWindow with single color
 * @param color -> color to Fill with
 * @return none
 */
void ST7789_Fill_Color(uint16_t color)
{
	ST7789_SetAddressWindow(0, 0, ST7789_WIDTH - 1, ST7789_HEIGHT - 1);
	ST7789_Select();

	#ifdef USE_DMA
		uint16_t row;
		uint8_t color_hi = color >> 8;
		uint8_t color_lo = color & 0xFF;
		for (row = 0U; row < ST7789_HEIGHT; row += ST7789_DMA_ROWS)
		{
			uint16_t rows = (uint16_t)(ST7789_HEIGHT - row);
			uint16_t bytes;
			uint16_t j;

			if (rows > ST7789_DMA_ROWS) {
				rows = ST7789_DMA_ROWS;
			}
			bytes = (uint16_t)(ST7789_WIDTH * rows * 2U);
			for (j = 0U; j < bytes; j += 2U) {
				disp_buf[j] = color_hi;
				disp_buf[j + 1] = color_lo;
			}
			ST7789_WriteData(disp_buf, bytes);
		}
	#else
		uint16_t i;
		uint16_t j;
		for (i = 0; i < ST7789_WIDTH; i++)
				for (j = 0; j < ST7789_HEIGHT; j++) {
					uint8_t data[] = {color >> 8, color & 0xFF};
					ST7789_WriteData(data, sizeof(data));
				}
	#endif
	ST7789_UnSelect();
}

/**
 * @brief Draw a Pixel
 * @param x&y -> coordinate to Draw
 * @param color -> color of the Pixel
 * @return none
 */
void ST7789_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
	if ((x >= ST7789_WIDTH) ||
		 (y >= ST7789_HEIGHT))	return;
	
	ST7789_SetAddressWindow(x, y, x, y);
	uint8_t data[] = {color >> 8, color & 0xFF};
	ST7789_Select();
	ST7789_WriteData(data, sizeof(data));
	ST7789_UnSelect();
}

/**
 * @brief Fill an Area with single color
 * @param xSta&ySta -> coordinate of the start point
 * @param xEnd&yEnd -> coordinate of the end point
 * @param color -> color to Fill with
 * @return none
 */
void ST7789_Fill(uint16_t xSta, uint16_t ySta, uint16_t xEnd, uint16_t yEnd, uint16_t color)
{
	if ((xSta >= ST7789_WIDTH) || (ySta >= ST7789_HEIGHT) ||
		(xEnd >= ST7789_WIDTH) || (yEnd >= ST7789_HEIGHT) ||
		(xSta > xEnd) || (ySta > yEnd))	return;
	ST7789_Select();
	uint16_t i, j;
	ST7789_SetAddressWindow(xSta, ySta, xEnd, yEnd);
	for (i = ySta; i <= yEnd; i++)
		for (j = xSta; j <= xEnd; j++) {
			uint8_t data[] = {color >> 8, color & 0xFF};
			ST7789_WriteData(data, sizeof(data));
		}
	ST7789_UnSelect();
}

/**
 * @brief Draw a big Pixel at a point
 * @param x&y -> coordinate of the point
 * @param color -> color of the Pixel
 * @return none
 */
void ST7789_DrawPixel_4px(uint16_t x, uint16_t y, uint16_t color)
{
	if ((x <= 0) || (x > ST7789_WIDTH) ||
		 (y <= 0) || (y > ST7789_HEIGHT))	return;
	ST7789_Select();
	ST7789_Fill(x - 1, y - 1, x + 1, y + 1, color);
	ST7789_UnSelect();
}

/**
 * @brief Draw a line with single color
 * @param x1&y1 -> coordinate of the start point
 * @param x2&y2 -> coordinate of the end point
 * @param color -> color of the line to Draw
 * @return none
 */
void ST7789_DrawLine(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,
        uint16_t color) {
	uint16_t swap;
    uint16_t steep = ABS(y1 - y0) > ABS(x1 - x0);
    if (steep) {
		swap = x0;
		x0 = y0;
		y0 = swap;

		swap = x1;
		x1 = y1;
		y1 = swap;
        //_swap_int16_t(x0, y0);
        //_swap_int16_t(x1, y1);
    }

    if (x0 > x1) {
		swap = x0;
		x0 = x1;
		x1 = swap;

		swap = y0;
		y0 = y1;
		y1 = swap;
        //_swap_int16_t(x0, x1);
        //_swap_int16_t(y0, y1);
    }

    int16_t dx, dy;
    dx = x1 - x0;
    dy = ABS(y1 - y0);

    int16_t err = dx / 2;
    int16_t ystep;

    if (y0 < y1) {
        ystep = 1;
    } else {
        ystep = -1;
    }

    for (; x0<=x1; x0++) {
        if (steep) {
            ST7789_DrawPixel(y0, x0, color);
        } else {
            ST7789_DrawPixel(x0, y0, color);
        }
        err -= dy;
        if (err < 0) {
            y0 += ystep;
            err += dx;
        }
    }
}

/**
 * @brief Draw a Rectangle with single color
 * @param xi&yi -> 2 coordinates of 2 top points.
 * @param color -> color of the Rectangle line
 * @return none
 */
void ST7789_DrawRectangle(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
	ST7789_Select();
	ST7789_DrawLine(x1, y1, x2, y1, color);
	ST7789_DrawLine(x1, y1, x1, y2, color);
	ST7789_DrawLine(x1, y2, x2, y2, color);
	ST7789_DrawLine(x2, y1, x2, y2, color);
	ST7789_UnSelect();
}

/** 
 * @brief Draw a circle with single color
 * @param x0&y0 -> coordinate of circle center
 * @param r -> radius of circle
 * @param color -> color of circle line
 * @return  none
 */
void ST7789_DrawCircle(uint16_t x0, uint16_t y0, uint8_t r, uint16_t color)
{
	int16_t f = 1 - r;
	int16_t ddF_x = 1;
	int16_t ddF_y = -2 * r;
	int16_t x = 0;
	int16_t y = r;

	ST7789_Select();
	ST7789_DrawPixel(x0, y0 + r, color);
	ST7789_DrawPixel(x0, y0 - r, color);
	ST7789_DrawPixel(x0 + r, y0, color);
	ST7789_DrawPixel(x0 - r, y0, color);

	while (x < y) {
		if (f >= 0) {
			y--;
			ddF_y += 2;
			f += ddF_y;
		}
		x++;
		ddF_x += 2;
		f += ddF_x;

		ST7789_DrawPixel(x0 + x, y0 + y, color);
		ST7789_DrawPixel(x0 - x, y0 + y, color);
		ST7789_DrawPixel(x0 + x, y0 - y, color);
		ST7789_DrawPixel(x0 - x, y0 - y, color);

		ST7789_DrawPixel(x0 + y, y0 + x, color);
		ST7789_DrawPixel(x0 - y, y0 + x, color);
		ST7789_DrawPixel(x0 + y, y0 - x, color);
		ST7789_DrawPixel(x0 - y, y0 - x, color);
	}
	ST7789_UnSelect();
}

/**
 * @brief Draw an Image on the screen
 * @param x&y -> start point of the Image
 * @param w&h -> width & height of the Image to Draw
 * @param data -> pointer of the Image array
 * @return none
 */
void ST7789_DrawImage(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *data)
{
	if ((x >= ST7789_WIDTH) || (y >= ST7789_HEIGHT))
		return;
	if ((x + w - 1) >= ST7789_WIDTH)
		return;
	if ((y + h - 1) >= ST7789_HEIGHT)
		return;

	ST7789_Select();
	ST7789_SetAddressWindow(x, y, x + w - 1, y + h - 1);
	ST7789_WriteData((uint8_t *)data, sizeof(uint16_t) * w * h);
	ST7789_UnSelect();
}

/**
 * @brief Invert Fullscreen color
 * @param invert -> Whether to invert
 * @return none
 */
void ST7789_InvertColors(uint8_t invert)
{
	ST7789_Select();
	ST7789_WriteCommand(invert ? 0x21 /* INVON */ : 0x20 /* INVOFF */);
	ST7789_UnSelect();
}

/** 
 * @brief Write a char
 * @param  x&y -> cursor of the start point.
 * @param ch -> char to write
 * @param font -> fontstyle of the string
 * @param color -> color of the char
 * @param bgcolor -> background color of the char
 * @return  none
 */
void ST7789_WriteChar(uint16_t x, uint16_t y, char ch, FontDef font, uint16_t color, uint16_t bgcolor)
{
	uint32_t i, b, j;
	#ifdef USE_DMA
	if (((size_t)font.width * (size_t)font.height * 2U) > sizeof(disp_buf)) {
		/* Reject a future oversized font instead of overflowing the shared
		 * glyph transfer buffer.
		 */
		return;
	}
	#endif
	ST7789_Select();
	ST7789_SetAddressWindow(x, y, x + font.width - 1, y + font.height - 1);

	#ifdef USE_DMA
	{
		size_t data_index = 0U;

		/* One DMA transaction per glyph avoids blocking the application on a
		 * separate HAL SPI call for every two-byte pixel.
		 */
		for (i = 0; i < font.height; i++) {
			b = font.data[(ch - 32) * font.height + i];
			for (j = 0; j < font.width; j++) {
				const uint16_t pixel = ((b << j) & 0x8000) ? color : bgcolor;
				disp_buf[data_index++] = (uint8_t)(pixel >> 8);
				disp_buf[data_index++] = (uint8_t)(pixel & 0xFFU);
			}
		}
		ST7789_WriteData(disp_buf, data_index);
	}
	#else
	for (i = 0; i < font.height; i++) {
		b = font.data[(ch - 32) * font.height + i];
		for (j = 0; j < font.width; j++) {
			if ((b << j) & 0x8000) {
				uint8_t data[] = {color >> 8, color & 0xFF};
				ST7789_WriteData(data, sizeof(data));
			}
			else {
				uint8_t data[] = {bgcolor >> 8, bgcolor & 0xFF};
				ST7789_WriteData(data, sizeof(data));
			}
		}
	}
	#endif
	ST7789_UnSelect();
}

/** 
 * @brief Write a string 
 * @param  x&y -> cursor of the start point.
 * @param str -> string to write
 * @param font -> fontstyle of the string
 * @param color -> color of the string
 * @param bgcolor -> background color of the string
 * @return  none
 */
void ST7789_WriteString(uint16_t x, uint16_t y, const char *str, FontDef font, uint16_t color, uint16_t bgcolor)
{
	ST7789_Select();
	while (*str) {
		if (x + font.width >= ST7789_WIDTH) {
			x = 0;
			y += font.height;
			if (y + font.height >= ST7789_HEIGHT) {
				break;
			}

			if (*str == ' ') {
				// skip spaces in the beginning of the new line
				str++;
				continue;
			}
		}
		ST7789_WriteChar(x, y, *str, font, color, bgcolor);
		x += font.width;
		str++;
	}
	ST7789_UnSelect();
}

/** 
 * @brief Draw a filled Rectangle with single color
 * @param  x&y -> coordinates of the starting point
 * @param w&h -> width & height of the Rectangle
 * @param color -> color of the Rectangle
 * @return  none
 */
void ST7789_DrawFilledRectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
	ST7789_Select();
	uint8_t i;

	/* Check input parameters */
	if (x >= ST7789_WIDTH ||
		y >= ST7789_HEIGHT) {
		/* Return error */
		return;
	}

	/* Check width and height */
	if ((x + w) >= ST7789_WIDTH) {
		w = ST7789_WIDTH - x;
	}
	if ((y + h) >= ST7789_HEIGHT) {
		h = ST7789_HEIGHT - y;
	}

	/* Draw lines */
	for (i = 0; i <= h; i++) {
		/* Draw lines */
		ST7789_DrawLine(x, y + i, x + w, y + i, color);
	}
	ST7789_UnSelect();
}

/** 
 * @brief Draw a Triangle with single color
 * @param  xi&yi -> 3 coordinates of 3 top points.
 * @param color ->color of the lines
 * @return  none
 */
void ST7789_DrawTriangle(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t x3, uint16_t y3, uint16_t color)
{
	ST7789_Select();
	/* Draw lines */
	ST7789_DrawLine(x1, y1, x2, y2, color);
	ST7789_DrawLine(x2, y2, x3, y3, color);
	ST7789_DrawLine(x3, y3, x1, y1, color);
	ST7789_UnSelect();
}

/** 
 * @brief Draw a filled Triangle with single color
 * @param  xi&yi -> 3 coordinates of 3 top points.
 * @param color ->color of the triangle
 * @return  none
 */
void ST7789_DrawFilledTriangle(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t x3, uint16_t y3, uint16_t color)
{
	ST7789_Select();
	int16_t deltax = 0, deltay = 0, x = 0, y = 0, xinc1 = 0, xinc2 = 0,
			yinc1 = 0, yinc2 = 0, den = 0, num = 0, numadd = 0, numpixels = 0,
			curpixel = 0;

	deltax = ABS(x2 - x1);
	deltay = ABS(y2 - y1);
	x = x1;
	y = y1;

	if (x2 >= x1) {
		xinc1 = 1;
		xinc2 = 1;
	}
	else {
		xinc1 = -1;
		xinc2 = -1;
	}

	if (y2 >= y1) {
		yinc1 = 1;
		yinc2 = 1;
	}
	else {
		yinc1 = -1;
		yinc2 = -1;
	}

	if (deltax >= deltay) {
		xinc1 = 0;
		yinc2 = 0;
		den = deltax;
		num = deltax / 2;
		numadd = deltay;
		numpixels = deltax;
	}
	else {
		xinc2 = 0;
		yinc1 = 0;
		den = deltay;
		num = deltay / 2;
		numadd = deltax;
		numpixels = deltay;
	}

	for (curpixel = 0; curpixel <= numpixels; curpixel++) {
		ST7789_DrawLine(x, y, x3, y3, color);

		num += numadd;
		if (num >= den) {
			num -= den;
			x += xinc1;
			y += yinc1;
		}
		x += xinc2;
		y += yinc2;
	}
	ST7789_UnSelect();
}

/** 
 * @brief Draw a Filled circle with single color
 * @param x0&y0 -> coordinate of circle center
 * @param r -> radius of circle
 * @param color -> color of circle
 * @return  none
 */
void ST7789_DrawFilledCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color)
{
	ST7789_Select();
	int16_t f = 1 - r;
	int16_t ddF_x = 1;
	int16_t ddF_y = -2 * r;
	int16_t x = 0;
	int16_t y = r;

	ST7789_DrawPixel(x0, y0 + r, color);
	ST7789_DrawPixel(x0, y0 - r, color);
	ST7789_DrawPixel(x0 + r, y0, color);
	ST7789_DrawPixel(x0 - r, y0, color);
	ST7789_DrawLine(x0 - r, y0, x0 + r, y0, color);

	while (x < y) {
		if (f >= 0) {
			y--;
			ddF_y += 2;
			f += ddF_y;
		}
		x++;
		ddF_x += 2;
		f += ddF_x;

		ST7789_DrawLine(x0 - x, y0 + y, x0 + x, y0 + y, color);
		ST7789_DrawLine(x0 + x, y0 - y, x0 - x, y0 - y, color);

		ST7789_DrawLine(x0 + y, y0 + x, x0 - y, y0 + x, color);
		ST7789_DrawLine(x0 + y, y0 - x, x0 - y, y0 - x, color);
	}
	ST7789_UnSelect();
}


/**
 * @brief Open/Close tearing effect line
 * @param tear -> Whether to tear
 * @return none
 */
void ST7789_TearEffect(uint8_t tear)
{
	ST7789_Select();
	ST7789_WriteCommand(tear ? 0x35 /* TEON */ : 0x34 /* TEOFF */);
	ST7789_UnSelect();
}


/** 
 * @brief A Simple test function for ST7789
 * @param  none
 * @return  none
 */
void ST7789_Test(void)
{
	ST7789_Fill_Color(WHITE);
	HAL_Delay(1000);
	ST7789_WriteString(10, 20, "Speed Test", Font_11x18, RED, WHITE);
	HAL_Delay(1000);
	ST7789_Fill_Color(CYAN);
    HAL_Delay(500);
	ST7789_Fill_Color(RED);
    HAL_Delay(500);
	ST7789_Fill_Color(BLUE);
    HAL_Delay(500);
	ST7789_Fill_Color(GREEN);
    HAL_Delay(500);
	ST7789_Fill_Color(YELLOW);
    HAL_Delay(500);
	ST7789_Fill_Color(BROWN);
    HAL_Delay(500);
	ST7789_Fill_Color(DARKBLUE);
    HAL_Delay(500);
	ST7789_Fill_Color(MAGENTA);
    HAL_Delay(500);
	ST7789_Fill_Color(LIGHTGREEN);
    HAL_Delay(500);
	ST7789_Fill_Color(LGRAY);
    HAL_Delay(500);
	ST7789_Fill_Color(LBBLUE);
    HAL_Delay(500);
	ST7789_Fill_Color(WHITE);
	HAL_Delay(500);

	ST7789_WriteString(10, 10, "Font test.", Font_16x26, GBLUE, WHITE);
	ST7789_WriteString(10, 50, "Hello Steve!", Font_7x10, RED, WHITE);
	ST7789_WriteString(10, 75, "Hello Steve!", Font_11x18, YELLOW, WHITE);
	ST7789_WriteString(10, 100, "Hello Steve!", Font_16x26, MAGENTA, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Rect./Line.", Font_11x18, YELLOW, BLACK);
	ST7789_DrawRectangle(30, 30, 100, 100, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Filled Rect.", Font_11x18, YELLOW, BLACK);
	ST7789_DrawFilledRectangle(30, 30, 50, 50, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Circle.", Font_11x18, YELLOW, BLACK);
	ST7789_DrawCircle(60, 60, 25, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Filled Cir.", Font_11x18, YELLOW, BLACK);
	ST7789_DrawFilledCircle(60, 60, 25, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Triangle", Font_11x18, YELLOW, BLACK);
	ST7789_DrawTriangle(30, 30, 30, 70, 60, 40, WHITE);
	HAL_Delay(1000);

	ST7789_Fill_Color(RED);
	ST7789_WriteString(10, 10, "Filled Tri", Font_11x18, YELLOW, BLACK);
	ST7789_DrawFilledTriangle(30, 30, 30, 70, 60, 40, WHITE);
	HAL_Delay(1000);

	//	If FLASH cannot storage anymore datas, please delete codes below.
	ST7789_Fill_Color(WHITE);
	ST7789_DrawImage(0, 0, 128, 128, (uint16_t *)saber);
	HAL_Delay(3000);
}
