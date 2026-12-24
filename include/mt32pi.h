//
// mt32pi.h
//
// mt32-pi - A baremetal MIDI synthesizer for Raspberry Pi
// Copyright (C) 2020-2023 Dale Whinham <daleyo@gmail.com>
//
// This file is part of mt32-pi.
//
// mt32-pi is free software: you can redistribute it and/or modify it under the
// terms of the GNU General Public License as published by the Free Software
// Foundation, either version 3 of the License, or (at your option) any later
// version.
//
// mt32-pi is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
// FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
// details.
//
// You should have received a copy of the GNU General Public License along with
// mt32-pi. If not, see <http://www.gnu.org/licenses/>.
//

#ifndef _mt32pi_h
#define _mt32pi_h

#include <circle/actled.h>
#include <circle/bcm54213.h>
#include <circle/bcmrandom.h>
#include <circle/cputhrottle.h>
#include <circle/devicenameservice.h>
#include <circle/gpiomanager.h>
#include <circle/i2cmaster.h>
#include <circle/interrupt.h>
#include <circle/logger.h>
#include <circle/multicore.h>
#include <circle/net/netsubsystem.h>
#include <circle/sched/scheduler.h>
#include <circle/sound/soundbasedevice.h>
#include <circle/spimaster.h>
#include <circle/timer.h>
#include <circle/types.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbmassdevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/usb/usbserial.h>
#include <deque>
#include <fatfs/ff.h>
#include <wlan/bcm4343.h>
#include <wlan/hostap/wpa_supplicant/wpasupplicant.h>

#include "midiserialdevice.h"
#include "config.h"
#include "control/control.h"
#include "control/mister.h"
#include "event.h"
#include "golem/heldkeys.h"
#include "golem/mt32mem.h"
#include "golem/params.h"
#include "lcd/ui.h"
#include "loudness.h"
#include "midiparser.h"
#include "nextaudioinput.h"
#include "net/applemidi.h"
#include "net/ftpdaemon.h"
#include "net/udpmidi.h"
#include "pisound.h"
#include "power.h"
#include "ringbuffer.h"
#include "synth/mt32romset.h"
#include "synth/mt32synth.h"
#include "synth/drumsynth.h"
#include "synth/dx7synth.h"
#include "synth/minisynthsynth.h"
#include "synth/opl3synth.h"
#include "synth/soundfontsynth.h"
#include "synth/synth.h"
#include "usbmidiencoder.h"

//#define MONITOR_TEMPERATURE

class CMT32Pi : CMultiCoreSupport, CPower, CMIDIParser, CAppleMIDIHandler, CUDPMIDIHandler, golem::ParamHost,
                golem::MT32Access
{
public:
	CMT32Pi(CI2CMaster* pI2CMaster, CSPIMaster* pSPIMaster, CInterruptSystem* pInterrupt, CGPIOManager* pGPIOManager, CMIDISerialDevice* pSerialDevice, CUSBHCIDevice* pUSBHCI);
	virtual ~CMT32Pi() override;

	bool Initialize(bool bSerialMIDIAvailable = true);

	virtual void Run(unsigned nCore) override;

private:
	enum class TLCDLogType
	{
		Startup,
		Error,
		Warning,
		Notice,
		Spinner,
	};

	static constexpr size_t MIDIRxBufferSize = 2048;
	static constexpr size_t MaxUSBMIDIDevices = 4;
	static constexpr size_t USBTxQueueSize = 4096;

	// Parser for MIDI arriving from USB devices or the Pisound (e.g. a
	// keyboard). Kept separate from the GPIO/network parser so the two byte
	// streams never interleave, and so Golem control messages are only
	// accepted from the host (the Next) that receives the replies.
	class CExternalMIDIParser : public CMIDIParser
	{
	public:
		CExternalMIDIParser(CMT32Pi* pOwner) : m_pOwner(pOwner) {}

	protected:
		virtual void OnShortMessage(u32 nMessage) override { m_pOwner->OnExternalShortMessage(nMessage); }
		virtual void OnSysExMessage(const u8* pData, size_t nSize) override { m_pOwner->OnExternalSysExMessage(pData, nSize); }

	private:
		CMT32Pi* m_pOwner;
	};

	// CPower
	virtual void OnEnterPowerSavingMode() override;
	virtual void OnExitPowerSavingMode() override;
	virtual void OnThrottleDetected() override;
	virtual void OnUnderVoltageDetected() override;

	// CMIDIParser
	virtual void OnShortMessage(u32 nMessage) override;
	virtual void OnSysExMessage(const u8* pData, size_t nSize) override;
	virtual void OnUnexpectedStatus() override;
	virtual void OnSysExOverflow() override;

	// MIDI from the external parser
	void OnExternalShortMessage(u32 nMessage);
	void OnExternalSysExMessage(const u8* pData, size_t nSize);

	// Shared MIDI handling and USB MIDI output
	void HandleShortMessage(u32 nMessage);

	// The mixer (golem/channelmap.h): the engine of each MIDI channel
	CSynthBase* EngineSynth(u8 nEngine) const;
	u8 ActiveEngine() const;
	size_t SynthsInUse(CSynthBase** pSynths) const;	// the active one first; up to 4
	void SetChannelEngine(u8 nChannel, u8 nEngine);
	u8 CheckChannelEngine(u8 nEngine) const;		// 0, or a TGolemError
	void QueueUSBShortMessage(u32 nMessage);
	void QueueUSBSysEx(const u8* pData, size_t nSize);
	void SendToHost(const u8* pData, size_t nSize);
	void FlushUSBMIDI();
	void SetUSBOutMode(CConfig::TMIDIUSBOut Mode);
	size_t GetUSBMIDIDeviceCount() const;

	// CAppleMIDIHandler
	virtual void OnAppleMIDIDataReceived(const u8* pData, size_t nSize) override { ParseMIDIBytes(pData, nSize); };
	virtual void OnAppleMIDIConnect(const CIPAddress* pIPAddress, const char* pName) override;
	virtual void OnAppleMIDIDisconnect(const CIPAddress* pIPAddress, const char* pName) override;

	// CUDPMIDIHandler
	virtual void OnUDPMIDIDataReceived(const u8* pData, size_t nSize) override { ParseMIDIBytes(pData, nSize); };

	// Initialization
	bool InitNetwork();
	bool InitMT32Synth();
	bool InitSoundFontSynth();
	bool InitOPL3Synth();
	bool InitMiniSynth();
	bool InitDX7Synth();
	bool InitDrumSynth();

	// Tasks for specific CPU cores
	void MainTask();
	void UITask();
	void AudioTask();

	void UpdateUSB(bool bStartup = false);
	void UpdateNetwork();
	void UpdateMIDI();
	void PurgeMIDIBuffers();
	size_t ReceiveSerialMIDI(u8* pOutData, size_t nSize);
	bool ParseCustomSysEx(const u8* pData, size_t nSize);
	bool ParseGolemSysEx(const u8* pData, size_t nSize);
	bool SendGolemResponse(u8 nTransaction, u8 nResponse, u8 nCommand, const u8* pPayload = nullptr, size_t nPayloadSize = 0);
	void SendGolemError(u8 nTransaction, u8 nCommand, u8 nError);
	void SendGolemStatus(u8 nTransaction);
	bool SaveGolemSettings();
	bool ClearGolemSettings();
	static bool IsValidAudioRoute(u8 nValue);
	static bool IsReadOnlyGolemParameter(u8 nParameter);
	static u8 Clip127(unsigned nValue) { return nValue > 127 ? 127 : static_cast<u8>(nValue); }
	bool SaveAudioRoute(u8 nValue);
	bool HasI2SClock() const;
	void ApplyI2STrim(int nPPM);

	// SET_PARAMETER settings, shared with area 10 of the parameter protocol.
	// False: no such parameter; bAvailable false: its engine is missing.
	bool GetGolemParameterLimits(u8 nParameter, u8& nMax, bool& bAvailable) const;
	u8 GetGolemParameter(u8 nParameter);
	void SetGolemParameter(u8 nParameter, u8 nValue);

	// Sound-parameter protocol (golem-next docs/sound-params.md), commands 07
	// onwards; mt32pi_params.cpp
	bool SendGolemFrame(const u8* pData, size_t nSize);
	virtual golem::ParamInfo Info() override;
	virtual u8 AreaRead(u8 nArea, uint32_t nAddress, size_t nSize, std::vector<u8>& Out) override;
	virtual u8 AreaWrite(u8 nArea, uint32_t nAddress, const u8* pData, size_t nSize, size_t& nBad) override;
	virtual u8 BlobCommit(u8 nType, u8 nTarget, std::vector<u8>&& File) override;
	virtual u8 BlobGet(u8 nType, u8 nOrigin, std::vector<u8>& File) override;
	u8 ReadSetting(u32 nSection, u32 nParameter, u8& nValue);
	u8 WriteSettings(u32 nAddress, const u8* pData, size_t nSize, size_t& nBad);
	u8 ReadOPL3(u8 nArea, u32 nAddress, size_t nSize, std::vector<u8>& Out);
	u8 WriteOPL3(u8 nArea, u32 nAddress, const u8* pData, size_t nSize, size_t& nBad);
	u8 ReadMT32Setting(u32 nParameter, u8& nValue);
	u8 WriteMT32Settings(u32 nAddress, const u8* pData, size_t nSize, size_t& nBad);

	// The MT-32's memory (golem/mt32mem.h): area 00 and 04, native RQ1, dumps
	virtual void ReadMunt(uint32_t nAddress, size_t nSize, uint8_t* pOut) override;
	virtual void SendDT1(const uint8_t* pMessage, size_t nSize) override;
	bool AnswerMT32Request(const u8* pData, size_t nSize);
	void SendRQ1Replies();

	void ProcessEventQueue();
	void ProcessButtonEvent(const TButtonEvent& Event);

	// Actions that can be triggered via events
	void SwitchSynth(TSynth Synth);
	void SwitchMT32ROMSet(TMT32ROMSet ROMSet);
	void NextMT32ROMSet();
	void SwitchSoundFont(size_t nIndex);
	void DeferSwitchSoundFont(size_t nIndex);
	void SetMasterVolume(s32 nVolume);

	const char* GetNetworkDeviceShortName() const;
	void LEDOn();
	void LCDLog(TLCDLogType Type, const char* pFormat...);

	CConfig* volatile m_pConfig;

	CTimer* m_pTimer;
	CActLED* m_pActLED;

	CI2CMaster* m_pI2CMaster;
	CSPIMaster* m_pSPIMaster;
	CInterruptSystem* m_pInterrupt;
	CGPIOManager* m_pGPIOManager;
	CMIDISerialDevice* m_pSerial;
	CUSBHCIDevice* m_pUSBHCI;
	FATFS m_USBFileSystem;
	bool m_bUSBAvailable;

	// Networking
	CNetSubSystem* m_pNet;
	CNetDevice* m_pNetDevice;
	CBcm4343Device m_WLAN;
	CWPASupplicant m_WPASupplicant;
	bool m_bNetworkReady;
	CAppleMIDIParticipant* m_pAppleMIDIParticipant;
	CUDPMIDIReceiver* m_pUDPMIDIReceiver;
	CFTPDaemon* m_pFTPDaemon;

	CBcmRandomNumberGenerator m_Random;

	CLCD* m_pLCD;
	unsigned m_nLCDUpdateTime;
	CUserInterface m_UserInterface;
#ifdef MONITOR_TEMPERATURE
	unsigned m_nTempUpdateTime;
#endif

	CControl* m_pControl;

	// MiSTer control interface
	CMisterControl m_MisterControl;
	unsigned m_nMisterUpdateTime;

	// Deferred SoundFont switch
	bool m_bDeferredSoundFontSwitchFlag;
	size_t m_nDeferredSoundFontSwitchIndex;
	unsigned m_nDeferredSoundFontSwitchTime;

	// Serial GPIO MIDI
	bool m_bSerialMIDIAvailable;
	bool m_bSerialMIDIEnabled;

	// USB devices
	CUSBMIDIDevice* m_pUSBMIDIDevices[MaxUSBMIDIDevices];
	CUSBSerialDevice* m_pUSBSerialDevice;
	CUSBBulkOnlyMassStorageDevice* volatile m_pUSBMassStorageDevice;

	bool m_bActiveSenseFlag;
	unsigned m_nActiveSenseTime;
	golem::CHeldKeys m_HeldKeys;	// for Active Sensing

	volatile bool m_bRunning;
	bool m_bRebootPending;
	unsigned m_nRebootTime;
	volatile bool m_bUITaskDone;
	volatile bool m_bTasksStarted;	// set by the main task: a panic from then on restarts the Pi
	bool m_bLEDOn;
	unsigned m_nLEDOnTime;

	// Audio output
	CSoundBaseDevice* m_pSound;
	CNextAudioInput* m_pNextAudio;
	// next_input_rate, kept to 8000-48000 Hz
	unsigned NextInputRate() const
	{
		const int n = m_pConfig->AudioNextInputRate;
		return n < 8000 ? 8000 : n > 48000 ? 48000 : static_cast<unsigned>(n);
	}

	// [golem] loudness: set by the main task, applied by the audio task
	volatile bool m_bLoudness;
	volatile unsigned m_nAudioLoad;		// Golem: percent, from the audio core
	volatile unsigned m_nAudioPeak;		// Golem: highest m_nAudioLoad since SET_PARAMETER 0C
	volatile unsigned m_nAudioGaps;		// Golem: output ran dry, since SET_PARAMETER 0E
	volatile float m_nNextInputGain;	// Golem: the Next's sound in the mix (SET_PARAMETER 0F)
	int m_nI2STrim;				// Golem: the Pi's I2S clock, ppm (SET_PARAMETER 28)
	Loudness::CLimiter m_Limiter;
	Loudness::CLimiter m_MixLimiter;	// keeps the synth plus the Next's sound from clipping

	// Extra devices
	CPisound* m_pPisound;

	// Synthesizers
	u8 m_nMasterVolume;
	CSynthBase* m_pCurrentSynth;
	u8 m_ChannelEngine[16];
	CMT32Synth* m_pMT32Synth;
	CSoundFontSynth* m_pSoundFontSynth;
	COPL3Synth* m_pOPL3Synth;
	CMiniSynthSynth* m_pMiniSynth;
	CDX7Synth* m_pDX7Synth;
	CDrumSynth* m_pDrumSynth;

	// MIDI receive buffer
	CRingBuffer<u8, MIDIRxBufferSize> m_MIDIRxBuffer;
	CExternalMIDIParser m_ExternalMIDIParser;   // USB MIDI devices and Pisound
	CExternalMIDIParser m_USBSerialMIDIParser;  // USB serial: a byte stream of its own

	// USB MIDI output
	CConfig::TMIDIUSBOut m_USBOutMode;
	unsigned m_nKeysToNextDropped;
	USBMIDI::CPacketQueue<USBTxQueueSize> m_USBTxQueue;
	size_t m_nUSBTxDroppedReported;

	// Event handling
	TEventQueue m_EventQueue;

	// Sound-parameter protocol: answers to the GPIO serial port
	golem::ParamProtocol m_ParamProtocol;

	// DT1 replies to native RQ1, sent one at a time from the main task, at
	// least 20 ms apart as the MT-32 asks for long DT1 messages
	std::deque<std::vector<u8>> m_RQ1Replies;
	unsigned m_nRQ1NextTime;

	static void EventHandler(const TEvent& Event);
	static void USBMIDIDeviceRemovedHandler(CDevice* pDevice, void* pContext);
	static void USBMIDIPacketHandler(unsigned nCable, u8* pPacket, unsigned nLength);
	static void IRQMIDIReceiveHandler(const u8* pData, size_t nSize);

	static void PanicHandler();

	static CMT32Pi* s_pThis;
};

#endif
