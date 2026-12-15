# AWR1843 (awr1843.tex)

```latex
\section{AWR1843}
The AWR1843AOP is a single-chip FMCW (Frequency Modulated Continuous Wave) radar from Texas Instruments, operating in the 76 to 81\,GHz band with 3 transmit and 4 receive antennas built into the chip package (AOP, antenna-on-package) \cite{TIAWR1843AOP}.
Besides the radio front end, the chip holds an ARM Cortex-R4F, a C674x DSP and a hardware accelerator, so all of the signal processing runs on the radar itself and only a list of detected objects is sent out.
The project uses it on TI's AWR1843AOPEVM evaluation board \cite{TIAOPEVM}, running a modified version of TI's mmWave demo firmware.

\subsection{Operating principle}
The AWR1843 sends out chirps, which are tones whose frequency rises steadidly, in this case from 77 to 78.86\,GHz in 18.64\,$\mu$s.
The echo from a target will arrive slightly delayed which can be mixed with the outgoing chirp inside the chip. due to the delay between the incomming and outgoing chirp this results in a constant $\Delta$ called the beat frequency with the formula;
\[
    \mathrm{beat\ frequency} = \frac{2 \times \mathrm{slope} \times \mathrm{distance}}{c}
\]
In layman terms; Distance becomes a frequency. the greater the $\Delta$ the greater the distance. The chip samples that beat signal and runs a FFT (Fast Fourier Transform) on it where each FFT bin corresponds to a distance.

The same idea can be used for both velocity and angle. Fire many chirps in a row and a moving target will show up with slightly difference $\Delta$ each time. that's the speed
an angled object (relative to the radar) will reach the antennas closest to it first, and the ones furthest away latest. that timing $\Delta$ is the angle

\subsection{Configuration}
During the configuration phase the following commands are parsed;
\begin{lstlisting}[language=C, literate={±}{{$\pm$}}1]
static const char *const RADAR_CFG[] = {
 "dfeDataOutputMode 1", //frame-based chirping
 "channelCfg 15 7 0", //12 virtual antennas
 "adcCfg 2 1", //complex I/Q samples
 "adcbufCfg -1 0 1 1 1", //~~||~~
 // !! slope 100 MHz/us, not TI's best_range 30: at 30 a target at 0.5 m beats at 100 kHz, below the 175/350 kHz
 // input high-pass, and anything closer than ~1.75 m vanishes. 100 gives ~18 m max range, 0.14 m resolution
 "profileCfg 0 77 8 7 18.64 0 0 100 1 133 12499 0 0 30", //shape of the chirp
 "chirpCfg 0 0 0 0 0 0 0 1", //chirp 1, TX1
 "chirpCfg 1 1 0 0 0 0 0 2", //chirp 2, TX2
 "chirpCfg 2 2 0 0 0 0 0 4", //chirp 3, TX3
 "frameCfg 0 2 16 0 " AWR1843_STR(AWR1843_FRAME_PERIOD_MS) " 1 0", //frame: chirp 1-3 looped 16 times, every 100 ms
 "lowPower 0 0", //default
 "guiMonitor -1 1 0 0 0 0 0", //point list + SNR. no heatmap
 "cfarCfg -1 0 2 8 4 3 0 15 1", //constant false alarm rate, range
 "cfarCfg -1 1 0 4 2 3 1 15 1", //constant false alarm rate, doppler
 "multiObjBeamForming -1 1 0.5", //2nd object at same range and speed if >= 0.5x the strongest
 "clutterRemoval -1 0", //objects with v=0m/s are shown
 "calibDcRangeSig -1 0 -5 8 256", //near-range spike cancellation off
 "extendedMaxVelocity -1 0", //extended speed range off, no more than ±44 km/h
 "lvdsStreamCfg -1 0 0 0", //default
 "compRangeBiasAndRxChanPhase 0.0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0", //no correction as no calibration was performed
 "measureRangeBiasAndRxChanPhase 0 1.5 0.2", //calibration mode off
 "CQRxSatMonitor 0 3 4 31 0", //required, disabled by analogMonitor
 "CQSigImgMonitor 0 65 4", //required, disabled by analogMonitor
 "analogMonitor 0 0", //both monitors off
 "aoaFovCfg -1 -90 90 -90 90", //full view
 "cfarFovCfg -1 0 0 18", //range 0-18 m
 "cfarFovCfg -1 1 -12.18 12.18", //full speed range
 "calibData 0 0 0", //recalibrate on every sensor start
};
\end{lstlisting}
\texttt{channelCfg 15 7 0} sets all 4 recieve antennas [15 = 0b1111] and all 3 transmit antennas [7 = 0b111]. The transmit antennas then take turns chirping, all of which is heard by the recievers. that gives a total of 4x3 = 12 virtual antennas which is enough to meassure azimuth and elevation.
\texttt{abc*Cfg} 16-bit complex (I/Q) samples, stored per antenna. The buffer hands each chirp to the processing hardware as soon as that chirp is done. both fields contain the only value the demo supports.

\texttt{profileCfg};
\begin{description}
    \item[0] profile ID, which the \texttt{chirpCfg} lines refer to
    \item[77] the starting frequency of the chirps
    \item[8] idle time between chirps (in $\mu$s)
    \item[7] ADC start delay from ramp begin (in $\mu$s)
    \item[18.64] ramp length (in $\mu$s)
    \item[0 0] TX output power back-off (0 = full power) and TX phase shifter (unused)
    \item[100] slope (MHz/$\mu$s)
    \item[1] TX start time from ramp begin (in $\mu$s)
    \item[133 \& 12499] 133 samples at 12.5\,Msps. sampling lasts 10.64\,$\mu$s
    \item[0 0] high pass filter at 175\,KHz and 350\,KHz
    \item[30] Rx gain (in dB)
\end{description}

The slope was raised from TI's default of 30 to 100\,MHz/$\mu$s. The receiver's high pass filter removes low beat frequencies, which belong to near targets, so at 30 a target at 0.5\,m beats at 100\,kHz and disappears below the filter, along with anything closer than roughly 1.75\,m. At 100 the same target beats at 333\,kHz.
The sampled bandwidth (10.64\,$\mu$s $\times$ 100\,MHz/$\mu$s = 1.064\,GHz) gives a range resolution of $c / 2B = 0.14$\,m, and the sample rate caps the maximum range at $f_s \times c / (2 \times \mathrm{slope}) = 18.75$\,m.

the three \texttt{chirpCfg} define chirp 0, 1 \& 2. all use profile 0, and the last value (1, 2, 4) are binary values (0001, 0010, 0100) defining the antenna to be used.

\texttt{frameCfg 0 2 16 0 100 1 0} loops chirp 0 to 2 sixteen times per frame, giving 48 chirps, and sends a frame every 100\,ms until stopped. The 100 comes from \texttt{AWR1843\_FRAME\_PERIOD\_MS}, which the ESP32 also uses to time its wake-ups.
One chirp takes 8 + 18.64 = 26.64\,$\mu$s, so one full round of the three transmit antennas takes 79.92\,$\mu$s. This sets the highest speed the radar can measure before the reading wraps around, $\lambda / (4 \times 79.92\,\mu\mathrm{s}) = \pm 12.18$\,m/s (about 44\,km/h), and with 16 loops the velocity resolution is 24.36 / 16 = 1.52\,m/s. \texttt{extendedMaxVelocity} could double that range, but is left off.

\texttt{guiMonitor -1 1 0 0 0 0 0} makes the radar output only the detected points and their SNR and noise values. The heatmaps and range profiles are left off, which keeps each frame at 224 to 352 bytes, small enough to fit in two ESPNOW packets.

The two \texttt{cfarCfg} lines set up the detector. CFAR (Constant False Alarm Rate) compares every cell with the average of its neighbours, skipping the guard cells right next to it so a target doesn't raise its own noise estimate, and reports a target if the cell is 15\,dB above that average.

\texttt{multiObjBeamForming -1 1 0.5} lets the radar report a second object at the same range and speed but a different angle, if it's at least half as strong as the first.

\texttt{clutterRemoval -1 0} is off, so objects at 0\,m/s, like parked cars, stay in the output. \texttt{calibDcRangeSig -1 0 -5 8 256} is off as well. It would cancel the spike close to 0\,m caused by the antennas coupling into each other. something that would later prove detrimental

\texttt{compRangeBiasAndRxChanPhase} holds a range offset and a phase correction for each of the 12 virtual antennas. As no calibration against a reflector was performed it's set to identity (0 offset, 12 x \texttt{1 0}), which leaves the angle and range accuracy uncalibrated. \texttt{measureRangeBiasAndRxChanPhase} is the mode that would measure these values, and is off.

\texttt{aoaFovCfg} and the two \texttt{cfarFovCfg} lines filter the detected points by angle, range and speed. They're set to the full view, 0 to 18\,m (just under the 18.75\,m maximum) and $\pm$12.18\,m/s, so nothing is filtered out.

\texttt{calibData 0 0 0} neither saves nor restores the RF calibration, so the radar recalibrates on every \texttt{sensorStart}, which is why that command is given a 3\,s timeout in the driver.

The remaining commands (\texttt{dfeDataOutputMode}, \texttt{lowPower}, \texttt{lvdsStreamCfg} and the three monitor commands) are required by the CLI and are left at their defaults or switched off.

\subsection{Custom TIAWR1843AOPEVM Firmware}
Due to a technical limitation of the esp32-c3-super-mini, usb wasn't a viable way to interface with the data uart lines of the awr1843aop as the esp32 only functions as a usb-client not a host. It was therefore necessary to flash custom firmware onto the awr1843 allowing for the j7 bluetooth header that originally only carried config uart at baud 115200 to also carry data lines at baudrate 921600. In practice the radar transmits at 892857 baud, as it derives its baud rate by dividing its 200\,MHz clock by a whole number, which puts it 3.1\,\% below the nominal rate \cite{TIMMWAVESDK}. The ESP32's UART is therefore set to exactly 892857 baud.
To achieve this, the firmware was modified to send the radar frames over the CLI UART instead of the separate DATA UART. As the J7 header now carries both DATA and CLI, the CLI baud rate was raised to match the original DATA baud, giving the frames the same bandwidth they had before. Additionally, binary write mode had to be switched on, as the default text mode inserts a \texttt{\textbackslash r} before every \texttt{0x0A} byte the radar sends, corrupting any frame that contains one.
This decision came with several caveats, like making it impossible to send a command and receive data simultaneously, and the \texttt{cmd ack} (command acknowledgement) arriving on the same line as, and possibly mixed in with, the real data, which will be addressed in this sub-section.

To deal with above mentioned caveats a mutex was implemented so a command and a data frame would never overlap. the radar has to be in a disabled state to be configured. Frames are additionally recognised by their ``magic word'' making them easy to recognisee.

\subsection{Driver Flow}
\textcolor{red}{needs rewritting}

On bootup the driver first configures the ESP32's UART at 892857 baud, clocked from the 40\,MHz crystal instead of the CPU bus so the baud rate doesn't drift when power management from the BSP changes the CPU speed.
As the radar stays powered when the ESP32 reboots, it may still be streaming, so the driver sends a blind \texttt{sensorStop}, discards whatever arrives in the next 200\,ms, and then sends empty lines until the radar answers with its \texttt{mmwDemo:/>} prompt. If it doesn't answer, the driver tries to work out why: no bytes at all points to the wiring, bytes without a prompt point to the baud rate, and an answer at 115200 baud means the radar still runs the stock firmware.
Once connected, \texttt{sensorStop} and \texttt{flushCfg} are sent, followed by the 27 config lines, each of which has to be acknowledged with \texttt{Done}. If any of these steps fail, the ESP32 blinks the number of the failed step on its LED and reboots.

During normal operation the radar is started with \texttt{sensorStart}, which is given a 3\,s timeout as the radar calibrates itself before replying. From then on the driver reads one frame at a time: it searches for the magic word, reads the 40-byte header, takes the frame length from it and reads the rest of the frame. A frame that times out or reports an invalid length is dropped, and the next read simply searches for the magic word again.
The radar can be paused with \texttt{sensorStop}, which keeps its configuration so a restart only needs \texttt{sensorStart}. Whether a plain \texttt{sensorStart} reapplies the configuration hasn't been checked yet.

On deinit the driver stops the radar, removes the UART driver and deletes the mutex. However, nothing in the current firmware calls it, so once streaming has started it runs until the ESP32 is powered off or rebooted.
```

# ESPNOW (espnow.tex)

```latex
\section{ESPNOW}
\textcolor{red}{needs rewritting}

The link layer sends the radar frames to the MKR over ESPNOW, Espressif's connectionless protocol that sends packets directly between chips without an access point. Version 1 of the protocol is used, as the MKR's NINA-W102 module can only receive that version.
The radio runs in station mode without ever joining a network, on channel 6, using Espressif's Long Range (LR) mode. LR trades speed for reach at roughly 0.25 to 0.5\,Mbit/s, which leaves plenty of room for the radar's 18 to 28\,kbit/s. Normal Wi-Fi devices can't hear LR packets, so the receiver has to run LR as well.
Packets are broadcast at 8.5\,dBm without encryption or pairing. As the MKR never acknowledges them, a successful send only confirms that the packet left the radio.

An ESPNOW packet holds at most 250 bytes, so each frame is split into packets with a 3-byte header: a frame sequence number, the packet's index and the total packet count. That leaves 247 bytes of radar data per packet, so a typical 352-byte frame takes 2 packets, and the header lets the MKR put the frame back together and notice missing packets.
Sending a frame only copies it into a queue holding up to 4 frames, so the radar task never waits on the radio. A separate task takes frames from the queue and sends them one packet at a time, waiting up to 100\,ms for each packet to be confirmed sent. If one packet fails, the rest of the frame is dropped, as a partial frame is useless to the receiver. If the queue is full, the new frame is dropped.

While on, the radio wakes every 100\,ms for a 5\,ms window, matching the radar's frame period so it can sleep in between.
The link layer also has functions for receiving, changing the transmit power and turning the radio off, but nothing in the current firmware uses them. They were meant for a planned bike mode, where the board would compare the signal strength of other boards' broadcasts, which hasn't been implemented. As built, the radio stays on at the default power and only transmits.
```

# BSP (bsp.tex)

```latex
\section{BSP}
\textcolor{red}{needs rewritting}

The BSP (Board Support Program) gathers everything that controls the board itself in one place: the pins, the LED, a scheduler, power management, memory statistics and the task that streams the radar frames. The other modules don't change the board's state themselves.
The radar UART uses GPIO20 and GPIO21, which are free because the debug console runs over the ESP32's built-in USB instead. The onboard LED on GPIO8 shows the board's state, blinking the number of a failed boot step or staying on while streaming.

The scheduler runs up to 8 periodic jobs from a single task. It sleeps until the next job is due, and if it falls behind it skips the missed runs instead of running them all at once. Its resolution is one FreeRTOS tick (10\,ms), and as all jobs share one task they have to be short. Currently the only job logs the heap statistics every 10 seconds.

The radar stream task reads frames from the driver and hands them to the link layer. As the radar sends a frame every 100\,ms, the task sleeps after each frame and wakes 15 to 25\,ms before the next one is due (15\,ms, rounded down to whole ticks), then waits at most 50\,ms for it. If a frame is missed the task loses sync and waits up to 200\,ms for the next one, which is longer than a frame period, so a frame is bound to arrive within it.

Power management lets the CPU switch between 40 and 160\,MHz depending on load, and is meant to put the chip into light sleep whenever all tasks are idle. As the UART can't receive in light sleep, a lock that blocks sleep is held during every exchange with the radar. During light sleep the UART's transmit pin is also disconnected and pulled low.

Some parts of the BSP are temporary. Light sleep is currently switched off, as it cuts the USB connection the debug log runs over, so as built the board never sleeps and the sleep lock has no effect. A debug function also logs the range of every detected point in each frame, which was used to compare the ESP32's frames with what the MKR receives.
Finally, the sleep lock is released as soon as a frame is queued for sending, relying on the Wi-Fi driver to keep the chip awake while it transmits. This hasn't been tested, as light sleep has been off the whole time.
```

# Sources (add to the report's .bib file)

```bibtex
@misc{TIMMWAVESDK,
    author       = {{Texas Instruments}},
    title        = {{mmWave SDK 03.06.02.00 LTS}},
    year         = {2024},
    howpublished = {\url{https://www.ti.com/tool/MMWAVE-SDK}},
}

@misc{TIAWR1843AOP,
    author       = {{Texas Instruments}},
    title        = {{AWR1843AOP Single-Chip 77- and 79-GHz FMCW mmWave Sensor Antennas-On-Package (AoP) Datasheet}},
    year         = {2026},
    howpublished = {\url{https://www.ti.com/lit/ds/symlink/awr1843aop.pdf}},
}

@misc{TIAOPEVM,
    author       = {{Texas Instruments}},
    title        = {{AWR1843AOP EVM User's Guide (SPRUIX8)}},
    year         = {2021},
    howpublished = {\url{https://www.ti.com/lit/ug/spruix8/spruix8.pdf}},
}
```
