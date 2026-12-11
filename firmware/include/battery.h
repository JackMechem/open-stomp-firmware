/* Battery level from the battery ADC: a calibration of this pedal's battery circuit (ADC reading, charge level and
 * cell voltage at 9 points), the same points the stock firmware uses so both show the same level
 * (analysis/battery.md). The input is the average of 8-bit samples (12-bit ADC1 IN2 >> 4). Below 178 the level is 0,
 * above 220 it is 100. Hardware-independent: the desktop harness checks it too. */
#pragma once

static const float bat_table[9][3] = {           /* ADC (8-bit), level %, battery V */
    {178, 0, 3.3f}, {183, 1, 3.4f}, {189, 2, 3.5f}, {195, 3, 3.6f}, {200, 8, 3.7f},
    {206, 35, 3.8f}, {211, 61, 3.9f}, {217, 75, 4.0f}, {220, 100, 4.1f},
};

/* col 1: level in percent, col 2: volts; linear between table points, clamped at both ends */
static inline float bat_interp(float adc8, int col)
{
    if (adc8 <= bat_table[0][0]) return bat_table[0][col];
    for (int i = 1; i < 9; i++)
        if (adc8 <= bat_table[i][0])
            return bat_table[i - 1][col] + (bat_table[i][col] - bat_table[i - 1][col]) *
                   (adc8 - bat_table[i - 1][0]) / (bat_table[i][0] - bat_table[i - 1][0]);
    return bat_table[8][col];
}
static inline int bat_percent(float adc8) { return (int)bat_interp(adc8, 1); }   /* truncated, like stock */
/* volts: past either end of the table, stock's average slope (0.8 V over 42 counts), so a reading that is
 * off the table shows how far off it is */
static inline int bat_millivolts(float adc8)
{
    float v = bat_interp(adc8, 2);
    if (adc8 < bat_table[0][0]) v = bat_table[0][2] - (bat_table[0][0] - adc8) * (0.8f / 42.0f);
    if (adc8 > bat_table[8][0]) v = bat_table[8][2] + (adc8 - bat_table[8][0]) * (0.8f / 42.0f);
    return (int)(v * 1000.0f + 0.5f);
}
