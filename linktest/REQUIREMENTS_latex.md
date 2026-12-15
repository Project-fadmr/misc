# Link test requirements and tests (linktest_tables.tex)

Needs `\usepackage{booktabs,tabularx,array}` in the preamble.

```latex

\begin{table}[htbp]
\centering
\footnotesize
\caption{Non-functional requirements for the radar to display radio link}
\label{tab:linktest-nfr}
\begin{tabularx}{\textwidth}{@{}l >{\raggedright\arraybackslash}X >{\raggedright\arraybackslash}p{2.6cm} >{\raggedright\arraybackslash}p{2.0cm} >{\raggedright\arraybackslash}p{1.5cm} >{\raggedright\arraybackslash}X@{}}
\toprule
\textbf{ID} & \textbf{Requirement} & \textbf{Metric (script output)} & \textbf{Threshold} & \textbf{Desk baseline (2026-12-15)} & \textbf{Rationale} \\
\midrule
NFR-01 & Radar frames reach the display side quickly & stream \texttt{rtt\_p95} / 2 & $\leq$ 25\,ms one way (p95) & 7.6\,ms & A car closing at 30\,km/h covers 0.2\,m in 25\,ms; small against the 1.5\,m red band \\
NFR-02 & No frame is badly late & stream \texttt{rtt\_max} / 2 & $\leq$ 50\,ms one way & 15\,ms & Half the 100\,ms frame period so a late frame never overlaps the next one \\
NFR-03 & Small-message latency is low & latency \texttt{rtt\_p99} & $\leq$ 20\,ms round trip & 10.1\,ms & Headroom for future control or acknowledgement messages \\
NFR-04 & Frame timing is steady & stream \texttt{jitter} & $\leq$ 10\,ms & 2.4\,ms & Keeps the distance and arrow updates evenly spaced at 10\,fps \\
NFR-05 & Few radar frames are lost & stream \texttt{frame\_loss\_\%} & $\leq$ 1\,\% & 0\,\% & One lost frame in 100 is one missing 100\,ms update every 10\,s \\
NFR-06 & Forward packet loss is low & stream and latency \texttt{fwd\_loss\_\%} & $\leq$ 1\,\% & 0\,\% & Isolates the C3 $\rightarrow$ NINA direction the product actually uses \\
NFR-07 & Retries absorb interference & \texttt{ack\_fail} / \texttt{pkts\_sent} and throughput \texttt{ack\_ok\_\%} & $\geq$ 99\,\% acknowledged & 100\,\% & Unicast hardware retries should hide short dropouts \\
NFR-08 & No duplicate packets are delivered & throughput \texttt{dups} & 0 per run & 0 & A duplicate frame would be shown twice and upset the arrow logic \\
NFR-09 & Link has bandwidth headroom & throughput \texttt{goodput\_kbit/s} at 250\,B & $\geq$ 140\,kbit/s & 492\,kbit/s & 5$\times$ the 28\,kbit/s peak radar stream (352\,B at 10\,fps) \\
NFR-10 & Link has signal margin & \texttt{rssi\_fwd} and \texttt{rssi\_back} & $\geq$ $-$80\,dBm & $-$52 / $-$37\,dBm & Leaves $\geq$ 15\,dB above LR mode sensitivity for fading and body blocking \\
NFR-11 & Performance holds over a ride & NFR-01 to NFR-08 over a long stream & all met for 10\,min; no timeout or reboot & not run & A short run hides slow leaks and drift \\
NFR-12 & Performance holds when mounted & NFR-01 to NFR-10 with boards in place on the bike & all met & not run & Real distance and the rider's body sit between radar and display \\
NFR-13 & Performance holds in a busy 2.4 GHz band & NFR-01 to NFR-08 with interference on channel 6 & all met & not run & Phones and Wi-Fi share channel 6 on the road \\
\bottomrule
\end{tabularx}
\end{table}

\begin{table}[htbp]
\centering
\footnotesize
\caption{Tests run with \texttt{linktest.py} and the requirements they verify}
\label{tab:linktest-tests}
\begin{tabularx}{\textwidth}{@{}>{\raggedright\arraybackslash}p{1.6cm} >{\raggedright\arraybackslash}p{1.5cm} >{\raggedright\arraybackslash}X >{\raggedright\arraybackslash}p{3.6cm} >{\raggedright\arraybackslash}X@{}}
\toprule
\textbf{Test} & \textbf{Verifies} & \textbf{Set-up} & \textbf{Command} & \textbf{Pass when} \\
\midrule
T-01 Latency & NFR-03 NFR-06 NFR-07 NFR-10 & Boards on a desk 1\,m apart & \texttt{./linktest.py -{}-{}tests latency -{}-{}latency-{}pings 1000} & \texttt{rtt\_p99} $\leq$ 20; \texttt{fwd\_loss\_\%} $\leq$ 1; \texttt{ack\_fail} $\leq$ 1\,\% of \texttt{pkts\_sent}; both RSSI $\geq$ $-$80 \\
T-02 Stream & NFR-01 NFR-02 NFR-04 NFR-05 NFR-06 & As T-01 & \texttt{./linktest.py -{}-{}tests stream -{}-{}stream-{}secs 60} & \texttt{rtt\_p95} $\leq$ 50; \texttt{rtt\_max} $\leq$ 100; \texttt{jitter} $\leq$ 10; \texttt{frame\_loss\_\%} $\leq$ 1 \\
T-03 Throughput & NFR-07 NFR-08 NFR-09 & As T-01 & \texttt{./linktest.py -{}-{}tests throughput -{}-{}sizes 32,\allowbreak 128,\allowbreak 250 -{}-{}blast-{}secs 10} & 250\,B \texttt{goodput\_kbit/s} $\geq$ 140; every \texttt{ack\_ok\_\%} $\geq$ 99; every \texttt{dups} = 0 \\
T-04 Endurance & NFR-11 & As T-01 & \texttt{./linktest.py -{}-{}tests stream -{}-{}stream-{}secs 600} & T-02 limits met; no \texttt{timed out} line; second-by-second \texttt{rtt avg} does not trend upwards \\
T-05 Mounted & NFR-12 & Radar board at the rear of the bike; display board on the handlebar; rider seated & \texttt{./linktest.py \textbar{} tee mounted.log} & T-01 to T-03 limits met \\
T-06 Range sweep & NFR-10 NFR-12 & Line of sight at 1\,m; 2\,m; 5\,m; 10\,m & \texttt{./linktest.py -{}-{}tests latency} & RSSI $\geq$ $-$80 at the mounted distance; note where loss starts \\
T-07 Interference & NFR-13 & As T-01 plus a phone hotspot or laptop streaming video on channel 6 within 1\,m & \texttt{./linktest.py -{}-{}tests latency,\allowbreak stream} & T-01 and T-02 limits met \\
\bottomrule
\end{tabularx}
\end{table}
```
