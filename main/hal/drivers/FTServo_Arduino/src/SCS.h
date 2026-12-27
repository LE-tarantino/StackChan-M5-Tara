/*
 * SCS.h
 * Communication layer of the protocol for FEETECH serial servos
 * Date: 2024.11.21
 * Author: txl
 */

#ifndef _SCS_H
#define _SCS_H

#include "INST.h"

class SCS{
public:
	SCS();
	SCS(u8 End);
	SCS(u8 End, u8 Level);
	int genWrite(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen);//ordinary write
	int regWrite(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen);//asynchronous write
	int RegWriteAction(u8 ID = 0xfe);//execute the asynchronous write
	void syncWrite(u8 ID[], u8 IDN, u8 MemAddr, u8 *nDat, u8 nLen);//synchronous write
	int writeByte(u8 ID, u8 MemAddr, u8 bDat);//write 1 byte
	int writeWord(u8 ID, u8 MemAddr, u16 wDat);//write 2 bytes
	int Read(u8 ID, u8 MemAddr, u8 *nData, u8 nLen);//read
	int readByte(u8 ID, u8 MemAddr);//read 1 byte
	int readWord(u8 ID, u8 MemAddr);//read 2 bytes
	int Ping(u8 ID);//ping
	int syncReadPacketTx(u8 ID[], u8 IDN, u8 MemAddr, u8 nLen);//send the packet for a synchronous read
	int syncReadPacketRx(u8 ID, u8 *nDat);//decode the answer to a synchronous read, returns the number of bytes, 0 after an error
	int syncReadRxPacketToByte();//decode one byte
	int syncReadRxPacketToWrod(u8 negBit=0);//decode two bytes, negBit is the bit for the direction, 0 = no direction
	void syncReadBegin(u8 IDN, u8 rxLen, u32 TimeOut);//begin a synchronous read
	void syncReadEnd();//end a synchronous read
	int Reset(u8 ID);//reset the state of the servo
	int Recal(u8 ID);//reset the middle position of the servo
	u8 getState() { return u8Status; }
	u8 getLastError() { return u8Error; }
public:
	u8 Level;//which instructions the servo answers
	u8 End;//byte order of the processor
	u8 u8Status;//state of the servo
	u8 u8Error;//state of the communication
	u8 syncReadRxPacketIndex;
	u8 syncReadRxPacketLen;
	u8 *syncReadRxPacket;
	u8 *syncReadRxBuff;
	u16 syncReadRxBuffLen;
	u16 syncReadRxBuffMax;
	u32 syncTimeOut;
protected:
	virtual int writeSCS(unsigned char *nDat, int nLen) = 0;
	virtual int readSCS(unsigned char *nDat, int nLen) = 0;
	virtual int readSCS(unsigned char *nDat, int nLen, unsigned long TimeOut) = 0;
	virtual int writeSCS(unsigned char bDat) = 0;
	virtual void rFlushSCS() = 0;
	virtual void wFlushSCS() = 0;
protected:
	void writeBuf(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen, u8 Fun);
	void Host2SCS(u8 *DataL, u8* DataH, u16 Data);//split one 16-bit number into two 8-bit numbers
	u16	SCS2Host(u8 DataL, u8 DataH);//combine two 8-bit numbers into one 16-bit number
	int	Ack(u8 ID);//read the answer
	int checkHead();//find the header of a frame
};
#endif