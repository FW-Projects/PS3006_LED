#include "ec11_handle.h"
#include "beep_handle.h"
#include "PS305D_handle.h"
#include "lcd_handle.h"

// 显示位置最大值（0~4）
#define DISPLAY_POS_MAX               4
// 调节步长定义
#define ADJUST_STEP_ONE               1
#define ADJUST_STEP_TEN               10
#define ADJUST_STEP_HUNDRED           100
#define ADJUST_STEP_THOUSAND          1000
// 计时阈值
#define SET_SHOW_TIMES_VAL            SET_SHOW_TIMES
#define CUR_SHOW_TIMEOUT_THRESHOLD    1300
// 事件处理结束标记
#define VOL_EC11_EVENT_END            VOL_EC11_END_EVENT
#define CUR_EC11_EVENT_END            CUR_EC11_END_EVENT
// 长按判定周期数
#define EC11_LONG_PRESS_TICKS         1000

void vol_ec11_event_handle(void);
void cur_ec11_event_handle(void);
void voltage_ec11_get_event(EC11_AnalyzeResult state);
void current_ec11_get_event(EC11_AnalyzeResult state_current);

static vol_ec11_event_e g_vol_ec11_event = VOL_EC11_END_EVENT;
static cur_ec11_event_e g_cur_ec11_event = CUR_EC11_END_EVENT;

/* 单边长按“已处理”标志 */
static bool g_vol_long_press_handled = false;
static bool g_cur_long_press_handled = false;

static uint16_t g_vol_long_press_time = 0;
static uint16_t g_cur_long_press_time = 0;

EC11_AnalyzeResult g_vol_ec11_analyze_result;
EC11_AnalyzeResult g_cur_ec11_analyze_result;
 
/* ---------------- 通用调节函数 ---------------- */

static void adjust_voltage(int step, bool is_add)
{
    uint16_t max_volt = (ps305d.General_parameters.voltage_limit_flag == true)
                        ? MAX_8400MV_VOLTAGE_DATA : MAX_VOLTAGE_DATA;
    uint16_t min_volt = MIN_VOLTAGE_DATA;
    uint32_t new_volt = ps305d.system_parameters.set_voltage_data;

    if (is_add)
    {
        new_volt += step;
        if (new_volt > max_volt)
        {
            new_volt = max_volt;
            ps305d.system_parameters.last_set_voltage_data = RESET_DATA;
        }
    }
    else
    {
        if (new_volt <= min_volt + step)
        {
            new_volt = min_volt;
            ps305d.system_parameters.last_set_voltage_data = RESET_DATA;
        }
        else
        {
            new_volt -= step;
        }
    }

    ps305d.system_parameters.set_voltage_data = new_volt;
}

static void adjust_current(int step, bool is_add)
{
    uint16_t max_cur = MAX_CURRENT_DATA;
    uint16_t min_cur = MIN_CURRENT_DATA;
    uint32_t new_cur = ps305d.system_parameters.set_current_data;

    if (is_add)
    {
        new_cur += step;
        if (new_cur > max_cur)
        {
            new_cur = max_cur;
            ps305d.system_parameters.last_set_current_data = RESET_DATA;
        }
    }
    else
    {
        if (new_cur <= min_cur + step)
        {
            new_cur = min_cur;
            ps305d.system_parameters.last_set_current_data = RESET_DATA;
        }
        else
        {
            new_cur -= step;
        }
    }

    ps305d.system_parameters.set_current_data = new_cur;
}

/* ---------------- 恢复出厂设置 ---------------- */

static void ec11_factory_reset(void)
{
    sbeep.cmd = BEEP_LONG;

    ps305d.system_parameters.set_voltage_data      = 450;
    ps305d.system_parameters.set_current_data      = 6000;

    ps305d.system_parameters.mod1_set_voltage_data = 450;
    ps305d.system_parameters.mod1_set_current_data = 6000;
    ps305d.mod1_ocp_mode                           = NO_OCP_MODE;

    ps305d.system_parameters.mod2_set_voltage_data = 450;
    ps305d.system_parameters.mod2_set_current_data = 6000;
    ps305d.mod2_ocp_mode                           = NO_OCP_MODE;

    ps305d.system_parameters.mod3_set_voltage_data = 450;
    ps305d.system_parameters.mod3_set_current_data = 6000;
    ps305d.mod3_ocp_mode                           = NO_OCP_MODE;

    ps305d.system_parameters.mod4_set_voltage_data = 450;
    ps305d.system_parameters.mod4_set_current_data = 6000;
    ps305d.mod4_ocp_mode                           = NO_OCP_MODE;

    ps305d.ocp_mode                                = NO_OCP_MODE;
    ps305d.General_parameters.voltage_limit_flag   = false;
    ps305d.General_parameters.current_limit_flag   = false;
    ps305d.lock_gate                               = UNLOCK;
    ps305d.speak_gate                              = SPEAK_OPEN;
    ps305d.output_state                            = NO_OUTPUT;

    ps305d.General_parameters.reset_flag           = true;
}

/* ---------------- EC11 总处理 ---------------- */

void ec11_handle(void)
{
    /* 电压 EC11 */
    EC11_ScanResult vol_scan_result = EC11_Scan(&voltage_ec11);
    g_vol_ec11_analyze_result = EC11_Analyze(&voltage_ec11, vol_scan_result);
    voltage_ec11_get_event(g_vol_ec11_analyze_result);
    vol_ec11_event_handle();

    /* 电流 EC11 */
    EC11_ScanResult cur_scan_result = EC11_Scan(&current_ec11);
    g_cur_ec11_analyze_result = EC11_Analyze(&current_ec11, cur_scan_result);
    current_ec11_get_event(g_cur_ec11_analyze_result);
    cur_ec11_event_handle();

     
}

/* ---------------- 电流 EC11 事件解析 ---------------- */

void current_ec11_get_event(EC11_AnalyzeResult state)
{
    static int set_time2 = SET_SHOW_TIMES_VAL;
    static int disp_vision_time = 0x00;
    static bool first_long_press = false;
    switch (state)
    {
    case EC11_ANALYZE_CW:
        if (ps305d.lock_gate == UNLOCK)
        {
            switch (ps305d.General_parameters.cur_display_position)
            {
                case 0:  g_cur_ec11_event = CURRENT_HUNDRED_ADD;   break;
                case 1:  g_cur_ec11_event = CURRENT_THOUSAND_ADD;  break;
                case 2:  g_cur_ec11_event = CURRENT_HUNDRED_ADD;   break;
                case 3:  g_cur_ec11_event = CURRENT_TEN_ADD;       break;
                case 4:  g_cur_ec11_event = CURRENT_ONE_ADD;       break;
                default: break;
            }
            ps305d.General_parameters.i_pid_update_flag = true;
            ps305d.General_parameters.last_cur_flicker_display_flag = true;
            ps305d.General_parameters.set_cur_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_CCW:
        if (ps305d.lock_gate == UNLOCK)
        {
            switch (ps305d.General_parameters.cur_display_position)
            {
                case 0:  g_cur_ec11_event = CURRENT_HUNDRED_REDUCE; break;
                case 1:  g_cur_ec11_event = CURRENT_THOUSAND_REDUCE;break;
                case 2:  g_cur_ec11_event = CURRENT_HUNDRED_REDUCE; break;
                case 3:  g_cur_ec11_event = CURRENT_TEN_REDUCE;     break;
                case 4:  g_cur_ec11_event = CURRENT_ONE_REDUCE;     break;
                default: break;
            }
            ps305d.General_parameters.i_pid_update_flag = true;
            ps305d.General_parameters.last_cur_flicker_display_flag = true;
            ps305d.General_parameters.set_cur_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_SHORT_CLICK:
        if (ps305d.lock_gate == UNLOCK)
        {
            g_cur_ec11_event = CURRENT_POSITION;
            ps305d.General_parameters.last_cur_flicker_display_flag = false;
            ps305d.General_parameters.set_cur_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_DOUBLE_CLICK:
        break;

    case EC11_ANALYZE_LONG_PRESS:
		if(first_long_press)
			break;
		 first_long_press = true;
		if(!g_cur_long_press_handled)
        g_cur_long_press_handled = true;
        break;

    case EC11_ANALYZE_LONG_RELEASE:
		first_long_press = false;
        g_cur_long_press_handled = false;
        g_vol_long_press_time = 0;
        break;

    case EC11_ANALYZE_KEY_CW:   break;
    case EC11_ANALYZE_KEY_CCW:  break;
    case EC11_ANALYZE_FAST_CW:  break;
    case EC11_ANALYZE_FAST_CCW: break;
    default: break;
    }
	
	if(g_cur_long_press_handled)
	{
	    g_cur_long_press_time ++;
		if(g_cur_long_press_time >= EC11_LONG_PRESS_TICKS)
		{
		    if(g_vol_long_press_handled)
			{
				if(ps305d.lock_gate == LOCK)
			    ec11_factory_reset();
				g_vol_long_press_handled = false;
			}
			else
			{
			    if (ps305d.lock_gate == LOCK)
                {
                    ps305d.check_vision_flag = true;
                    disp_vision_time = SET_SHOW_TIMES; 
					sbeep.cmd = BEEP_LONG;
                }
				g_cur_long_press_handled = false;
 
 			}
		}
	}
	else
	{
	    g_cur_long_press_time = 0;
	}

     

    if (ps305d.check_vision_flag == true)
    {
        disp_vision_time--;
        if (disp_vision_time <= 0)
        {
            ps305d.check_vision_flag = false;
        }
    }

    /* 电流显示超时处理 */
    if (ps305d.General_parameters.cur_display_position != 0)
    {
        if (state == EC11_ANALYZE_NO_ACTION)
        {
            ps305d.General_parameters.last_cur_flicker_display_flag = false;
            set_time2--;
            if (set_time2 <= 0)
            {
                set_time2 = SET_SHOW_TIMES;
                ps305d.General_parameters.cur_display_position = 0;
                ps305d.General_parameters.set_cur_flag = false;
                actual_display_times = 0x00;
                ps305d.system_parameters.last_actual_current_data = 0xffff;
            }
        }
        else
        {
            set_time2 = SET_SHOW_TIMES;
        }
    }
}

/* ---------------- 电压 EC11 事件解析 ---------------- */

void voltage_ec11_get_event(EC11_AnalyzeResult state)
{
    static int set_time1 = SET_SHOW_TIMES_VAL;
    static bool first_long_press = false;
    switch (state)
    {
    case EC11_ANALYZE_CW:
        if (ps305d.lock_gate == UNLOCK)
        {
            switch (ps305d.General_parameters.vol_display_position)
            {
                case 0:  g_vol_ec11_event = VOLTAGE_TEN_ADD;       break;
                case 1:  g_vol_ec11_event = VOLTAGE_THOUSAND_ADD;  break;
                case 2:  g_vol_ec11_event = VOLTAGE_HUNDRED_ADD;   break;
                case 3:  g_vol_ec11_event = VOLTAGE_TEN_ADD;       break;
                case 4:  g_vol_ec11_event = VOLTAGE_ONE_ADD;       break;
                default: break;
            }
            ps305d.General_parameters.v_pid_update_flag = true;
            ps305d.General_parameters.pid_update_times = 0x00;
            ps305d.General_parameters.last_vol_flicker_display_flag = true;
            ps305d.General_parameters.set_vol_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_CCW:
        if (ps305d.lock_gate == UNLOCK)
        {
            switch (ps305d.General_parameters.vol_display_position)
            {
                case 0:  g_vol_ec11_event = VOLTAGE_TEN_REDUCE;     break;
                case 1:  g_vol_ec11_event = VOLTAGE_THOUSAND_REDUCE;break;
                case 2:  g_vol_ec11_event = VOLTAGE_HUNDRED_REDUCE; break;
                case 3:  g_vol_ec11_event = VOLTAGE_TEN_REDUCE;     break;
                case 4:  g_vol_ec11_event = VOLTAGE_ONE_REDUCE;     break;
                default: break;
            }
            ps305d.General_parameters.v_pid_update_flag = true;
            ps305d.General_parameters.pid_update_times = 0x00;
            ps305d.General_parameters.last_vol_flicker_display_flag = true;
            ps305d.General_parameters.set_vol_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_FAST_CW:  break;
    case EC11_ANALYZE_FAST_CCW: break;

    case EC11_ANALYZE_SHORT_CLICK:
        if (ps305d.lock_gate == UNLOCK)
        {
            g_vol_ec11_event = VOLTAGE_POSITION;
            ps305d.General_parameters.last_vol_flicker_display_flag = false;
            ps305d.General_parameters.set_vol_flag = true;
            sbeep.cmd = BEEP_SHORT;
        }
        break;

    case EC11_ANALYZE_DOUBLE_CLICK:
        break;

    case EC11_ANALYZE_LONG_PRESS:
		if(first_long_press)
			break;
		first_long_press = true;
		if(!g_vol_long_press_handled)
        g_vol_long_press_handled = true;
        break;

    case EC11_ANALYZE_LONG_RELEASE:
		first_long_press = false;
        g_vol_long_press_handled = false;
        g_vol_long_press_time = 0;
        break;

    case EC11_ANALYZE_KEY_CW:  break;
    case EC11_ANALYZE_KEY_CCW: break;
    default: break;
    }

    if(g_vol_long_press_handled)
	{
	    g_vol_long_press_time ++;
		if(g_vol_long_press_time >= EC11_LONG_PRESS_TICKS)
		{
		    if(g_cur_long_press_handled)
			{
				if(ps305d.lock_gate == LOCK)
			    ec11_factory_reset();
				g_cur_long_press_handled = false;
			}
			else
			{
			    ps305d.lock_gate = (ps305d.lock_gate == UNLOCK) ? LOCK : UNLOCK;
			    sbeep.cmd = BEEP_LONG;
				g_vol_long_press_handled = false;
			}

		}
	}
	else
	{
	    g_vol_long_press_time = 0;
	}

    /* 电压显示超时处理 */
    if (ps305d.General_parameters.vol_display_position != 0)
    {
        if (state == EC11_ANALYZE_NO_ACTION)
        {
            ps305d.General_parameters.last_vol_flicker_display_flag = false;
            set_time1--;
            if (set_time1 <= 0)
            {
                set_time1 = SET_SHOW_TIMES;
                ps305d.General_parameters.vol_display_position = 0;
                ps305d.General_parameters.set_vol_flag = false;
                ps305d.system_parameters.actual_display_times1 = 0x00;
                ps305d.system_parameters.last_actual_voltage_data = 0xffff;
            }
        }
        else
        {
            set_time1 = SET_SHOW_TIMES;
        }
    }
}

/* ---------------- 电压 EC11 事件处理 ---------------- */

void vol_ec11_event_handle(void)
{
    switch (g_vol_ec11_event)
    {
        case VOLTAGE_ONE_ADD:      adjust_voltage(ADJUST_STEP_ONE, true);        break;
        case VOLTAGE_TEN_ADD:      adjust_voltage(ADJUST_STEP_TEN, true);        break;
        case VOLTAGE_HUNDRED_ADD:  adjust_voltage(ADJUST_STEP_HUNDRED, true);    break;
        case VOLTAGE_THOUSAND_ADD: adjust_voltage(ADJUST_STEP_THOUSAND, true);   break;
        case VOLTAGE_ONE_REDUCE:   adjust_voltage(ADJUST_STEP_ONE, false);       break;
        case VOLTAGE_TEN_REDUCE:   adjust_voltage(ADJUST_STEP_TEN, false);       break;
        case VOLTAGE_HUNDRED_REDUCE: adjust_voltage(ADJUST_STEP_HUNDRED, false); break;
        case VOLTAGE_THOUSAND_REDUCE:adjust_voltage(ADJUST_STEP_THOUSAND, false);break;

        case VOLTAGE_POSITION:
            ps305d.General_parameters.vol_display_position++;
            ps305d.General_parameters.cur_display_position = 0;
            if (ps305d.General_parameters.vol_display_position > DISPLAY_POS_MAX)
            {
                ps305d.General_parameters.vol_display_position = 0;
            }
            ps305d.General_parameters.last_vol_flicker_display_flag = false;
            break;

        case VOL_EC11_EVENT_END:
        default:
            break;
    }

    g_vol_ec11_event = VOL_EC11_EVENT_END;
}

/* ---------------- 电流 EC11 事件处理 ---------------- */

void cur_ec11_event_handle(void)
{
    switch (g_cur_ec11_event)
    {
        case CURRENT_ONE_ADD:      adjust_current(ADJUST_STEP_ONE, true);        break;
        case CURRENT_TEN_ADD:      adjust_current(ADJUST_STEP_TEN, true);        break;
        case CURRENT_HUNDRED_ADD:  adjust_current(ADJUST_STEP_HUNDRED, true);    break;
        case CURRENT_THOUSAND_ADD: adjust_current(ADJUST_STEP_THOUSAND, true);   break;
        case CURRENT_ONE_REDUCE:   adjust_current(ADJUST_STEP_ONE, false);       break;
        case CURRENT_TEN_REDUCE:   adjust_current(ADJUST_STEP_TEN, false);       break;
        case CURRENT_HUNDRED_REDUCE: adjust_current(ADJUST_STEP_HUNDRED, false); break;
        case CURRENT_THOUSAND_REDUCE:adjust_current(ADJUST_STEP_THOUSAND, false);break;

        case CURRENT_POSITION:
            ps305d.General_parameters.vol_display_position = 0;
            ps305d.General_parameters.cur_display_position++;
            if (ps305d.General_parameters.cur_display_position > DISPLAY_POS_MAX)
            {
                ps305d.General_parameters.cur_display_position = 0;
            }
            ps305d.General_parameters.last_cur_flicker_display_flag = false;
            break;

        case CUR_EC11_EVENT_END:
        default:
            break;
    }

    g_cur_ec11_event = CUR_EC11_EVENT_END;
}
