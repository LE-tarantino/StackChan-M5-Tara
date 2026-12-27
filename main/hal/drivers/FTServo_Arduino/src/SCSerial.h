/*
 * SCSerial.h
 * Hardware layer for FEETECH serial servos
 * Date: 2024.11.22
 * Author: txl
 */

#ifndef _SCSERIAL_H
#define _SCSERIAL_H

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "SCS.h"

class SCSerial : public SCS
{
public:
	SCSerial();
	SCSerial(u8 End);
	SCSerial(u8 End, u8 Level);
	bool begin(uart_port_t uart_num, int baud_rate, int tx_pin, int rx_pin, int buf_size = 1024);
	void end();

protected:
	int writeSCS(unsigned char *nDat, int nLen);//write nLen bytes
	int readSCS(unsigned char *nDat, int nLen);//read nLen bytes
	int readSCS(unsigned char *nDat, int nLen, unsigned long TimeOut);
	int writeSCS(unsigned char bDat);//write 1 byte
	void rFlushSCS();//
	void wFlushSCS();//
public:
	unsigned long IOTimeOut;//timeout for reading and writing
	uart_port_t uart_num;//number of the serial port
};

#endif