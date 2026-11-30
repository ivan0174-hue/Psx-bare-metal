// PSXPi - kernel Circle: inizializzazione hardware e ciclo principale
#ifndef PSXPI_KERNEL_H
#define PSXPI_KERNEL_H

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/serial.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/cputhrottle.h>
#include <circle/logger.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/input/console.h>
#include <circle/sound/soundbasedevice.h>
#include <SDCard/emmc.h>
#include <fatfs/ff.h>

#include "video.h"
#include "input.h"

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	bool Initialize (void);
	TShutdownMode Run (void);

private:
	static void PollUSB (void *pParam);
	void ScanDevices (void);
	CSoundBaseDevice *CreateSound (void);
	void WaitMenuRelease (void);

private:
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CCPUThrottle		m_CPUThrottle;
	CDeviceNameService	m_DeviceNameService;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CEMMCDevice		m_EMMC;
	FATFS			m_FileSystem;
	CUSBHCIDevice		m_USBHCI;
	CConsole		m_Console;

	CVideo			m_Video;
	CInput			m_Input;
	bool			m_bKeyboardAttached;
};

#endif
