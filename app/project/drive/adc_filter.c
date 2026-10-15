#include "adc_filter.h"

#include <stdio.h>
#include <string.h>




// DMA »º´æ (16¸ö³¤¶È£¬ÕýºÃ14Î»)
uint16_t adc_dma_buf[OVER_SAMPLE_TIMES] = {0};


filter_t ADC_VTG;
filter_t ADC_CRT;
filter_t ADC_TYPEC_CRT;
filter_t ADC_USB_CRT;
uint16_t get_adcval(adc_channel_select_type adc_channel);
uint32_t move_average_filter(filter_t *filter);


uint8_t filter_init(filter_t * filter,adc_channel_select_type adc_channel)
{
	if(filter == NULL)
	{
	    return 1;
	}
	
	uint8_t i = 0;
	
	for(i = 0;i<WINDOW_SIZE; i++)
	{
	    filter->input_data[i] = 0;
	}

	filter->adc_channel = adc_channel;
    filter->cur_count = 0;
	filter->sum = 0;
	
  return 0;
}


uint16_t get_adcval(adc_channel_select_type adc_channel)
{
    adc_ordinary_channel_set(ADC2, adc_channel, 1,
                             ADC_SAMPLETIME_239_5);	 
    adc_ordinary_software_trigger_enable(ADC2, TRUE);						 

    while (!adc_flag_get(ADC2, ADC_CCE_FLAG));								 

    return adc_ordinary_conversion_data_get(ADC2);							 
}

/*
*»ñÈ¡adcÆ½¾ùÖµ
*adc_channel£ºÒª»ñÈ¡µÄÍ¨µÀ
*times£º×Ü´ÎÊý
*È¥µôµÚÒ»ºÍ×îºóÒ»¸öÊý¾ÝÔÙÈ¡Æ½¾ùÖµ¡£
*/

uint16_t get_adcval_average(adc_channel_select_type adc_channel, uint8_t times)
{
    uint16_t adc_val[times] ;
    uint32_t adc_valsum = 0;
    uint8_t cut;

    for (cut = 0; cut < times; cut++)							//¶à´Î»ñÈ¡adcµÄÖµ
    {
        adc_val[cut] = get_adcval(adc_channel);
    }

    for (cut = 1; cut < times - 1; cut++)						//È¥µôµÚÒ»´ÎºÍ×îºóÒ»´ÎµÄÖµ
    {
        adc_valsum += adc_val[cut];
    }

    return adc_valsum / (times - 2);						//·µ»ØÆ½¾ùÖµ
}



uint32_t move_average_filter(filter_t *filter)
{
    if (filter->cur_count < WINDOW_SIZE)
    {
        filter->input_data[filter->cur_count] = get_adcval(filter->adc_channel);
        filter->sum += filter->input_data[filter->cur_count];
        filter->cur_count++;
        return filter->sum / filter->cur_count;
    }
    else
    {
        filter->sum -= filter->sum / WINDOW_SIZE;
        filter->sum += get_adcval(filter->adc_channel);
        return filter->sum / WINDOW_SIZE;
    }
}



/*
*¹ý²ÉÑù
*adc_channel£ºÒª»ñÈ¡µÄÍ¨µÀ
*times£º×Ü´ÎÊý
*È¥µôµÚÒ»ºÍ×îºóÒ»¸öÊý¾ÝÔÙÈ¡Æ½¾ùÖµ¡£
*/
uint32_t moving_average(filter_t *f, uint32_t new_val)
{
    if (f->cur_count < WINDOW_SIZE)
    {
        f->input_data[f->cur_count] = new_val;
        f->sum += new_val;
        f->cur_count++;
        return f->sum / f->cur_count;
    }
    else
    {
        // ÕæÕý»¬´°£º¼õ¾ÉÖµ + ¼ÓÐÂÖµ
        f->sum -= f->input_data[f->index];
        f->input_data[f->index] = new_val;
        f->sum += new_val;
        f->index = (f->index + 1) % WINDOW_SIZE;
        return f->sum / WINDOW_SIZE;
    }
}


// ÇóÆ½¾ù£º²É10´Î ¡ú È¥µôÊ×Î² ¡ú ÇóÆ½¾ù£¨ÎÈ¶¨ÂË²¨£©
uint16_t get_average(void)
{
    uint16_t adc_val[10];
    uint32_t adc_valsum = 0;
    uint8_t cut;

    // Á¬Ðø²É¼¯ 10 ´Î 13bit ¹ý²ÉÑùÖµ
    for (cut = 0; cut < 10; cut++)
    {
        uint32_t sum = 0;  // ? Ã¿´Î±ØÐëÇåÁã£¡

        // 4´Î¹ý²ÉÑùÀÛ¼Ó
        for(uint8_t i=0; i<OVER_SAMPLE_TIMES; i++)
        {
            sum += adc_dma_buf[i];
        }

        adc_val[cut] = sum >> OVERSAMPLE_RIGHT_SHIFT; // 13bitÖµ
    }

    // È¥µôµÚ 0 ¸öºÍµÚ 9 ¸ö£¬ÀÛ¼ÓÖÐ¼ä 8 ¸ö
    for (cut = 1; cut < 9; cut++)
    {
        adc_valsum += adc_val[cut];
    }

    // ·µ»Ø 8¸öµÄÆ½¾ùÖµ
    return adc_valsum / 8;
}
