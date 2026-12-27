#include <LPC214x.h>
#include "app_config.h"
#include "spi.h"
#include "board.h"

#define EEPROM_CS (1UL << 7)

void spi_init(void)
{
    PINSEL0 &= ~(0xFFUL << 8);

    PINSEL0 |= (1UL << 8) |
               (1UL << 10) |
               (1UL << 12);

    S0SPCCR = 14;
    S0SPCR = 0x38;

    IO0SET = EEPROM_CS;
    IO0DIR |= EEPROM_CS;
}

u8 spi_transfer(u8 data)
{
    S0SPDR = data;

    while (!(S0SPSR & (1UL << 7)));

    return (u8)S0SPDR;
}

void spi_select(u8 selected)
{
    delay_ms(1);

    if(selected)
        IO0CLR = EEPROM_CS;
    else
        IO0SET = EEPROM_CS;

    delay_ms(1);
}
