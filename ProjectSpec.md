# CSC 475 - Project Design Specification

## SP8 - Project Specs

## Project Overview

Almost always, a reference track is a vital tool in helping a mixing engineer achieve the mix they want. However, picking out what exactly makes the reference mix work is often troublesome and misleading. Our project aims to simplify the process of using a reference track with an analytical plugin. Based on the Juce framework, this plugin will take both the user’s mix and a reference track as input, separating stems in the reference to compare parameters such as loudness, dynamic range, and frequency characteristics. The plugin will provide the user with information based on each parameter, highlighting discrepancies between the stems from the mix and those from the reference track. These parameters include loudness, panning, overall equalization, and dynamic range. This plugin will also provide some corrective equalization and dynamic range adjustments to the user’s tracks in order to help guide the user towards the sound of their reference.

## Datasets and Libraries

The datasets we plan on using are mostly related to stem separation of the reference track. In particular, we need to go beyond the standard 4-track stem separation that includes drums, bass, vocals, and everything else. Specifically, we need to find a way to further separate the drums tracks into kick, snare, toms, and cymbals. We also need to separate instruments such as piano, guitars, brass, and winds from each other. Some are listed in the bibliography below.

## Timeline + Objectives

| Objective | Date |
|---|---|
| JUCE Environment / Git Repo Setup | Oct. 23 |
| Simple UI | Nov. 1 |
| Input of reference track and DAW track | Nov. 1 |
| Stem Separation, artifact cleanup | Nov. 7 |
| Instrument Loudness Comparison | Nov. 27 |
| Instrument Panning Comparison | Nov. 27 |
| Instrument Frequency Spectra Comparison | Nov. 27 |
| Instrument Dynamic Range Comparison | Nov. 27 |
| Final Recommendations, any auto processing of the master track. | Dec. 10 |
| Investigation on future work regarding detecting the usage of time-based effects in audio, final report. | Dec. 10 |

## Team Member Roles and Objectives

## Austin Goertz

* **Objective:** Take audio input from reference and from user’s DAW.
  * PI1 (basic): Record button on UI prompts user to play audio from DAW into a buffer.
  * PI2 (expected): Plugin allows users to upload reference audio files from their computer.
  * PI3 (expected): UI guides users through source selection and playback of individual sources.
  * PI4 (expected): Plugin works on stem tracks and allows users to record audio from the stem.
  * PI5 (advanced): Plugin has multiple buffers for storing multiple sources, user can select name of source and record to the respective buffer.
  * PI6 (advanced): Plugin allows users to select which subset of audio to use as a mix reference.

* **Objective:** Dynamic Range Comparison
  * PI1 (basic): Research the best metrics to collect for an accurate dynamic range comparison between tracks.
  * PI2 (basic): Get dynamic range relative metrics out of our stems.
  * PI3 (expected): Compare dynamic range across our different stems. Output statements telling the user how much more or less their sources are compressed when compared to the reference.
  * PI4 (expected): If the reference track is mastered, add the functionality to auto-master or standardize the dynamic range between the 2 tracks in order to make a fair comparison.
  * PI5 (advanced): Have the plugin apply corrective dynamic range adjustments to tracks (compression, limiting, expansion) based on the plugin’s comparative analysis.

## Cade McBeth

* **Objective:** Implement plugin’s UI
  * PI1 (basic): Plugin window opens, display text.
  * PI2 (basic): Clickable Buttons (Import reference, change reference, isolate specific source) and clear information about the window of reference track we are looking at (duration, source).
  * PI3 (expected): Clean display and professional layout that is self-documented.
  * PI4 (expected): Multiple windows to control corrective measures applied to track.
  * PI5 (advanced): Compression graphs and EQ spectrograms showing the comparison between the reference and user track.

* **Objective:** Implement instrument frequency spectra comparison
  * PI1 (basic): Collect a specified range of frequency values for both reference and user sounds, storing them both into arrays
  * PI2 (basic): Produce magnitude spectrum for both sounds.
  * PI3 (expected): Separate frequency ranges into bands based on source, allowing more specific analysis for different instruments.
  * PI4 (expected): Implement frequency comparison between sources, noting high magnitude bands and the character / shape differences between the reference and user sound.
  * PI5 (advanced): Have the plugin apply corrective EQ to the user source, modelling it after the reference source.

## Ace Mayeux

* **Objective:** Stem Separation and Normalization
  * PI1 (basic): Separate Common sources from the reference track, including drums, bass, and everything else (guitars, piano, sax, etc.)
  * PI2 (expected): Separate different sources in the drum mix, including kick, snare, and cymbals.
  * PI3 (expected): Get parameters out of each separated stem. Relative loudness metrics include peak amplitude per stem (dBFS), RMS level per stem (dB), integrated loudness per stem (LUFS, ITU-R BS.1770), stem-to-mix ratio (dB), stem-to-stem ratios (dB) such as vocal to bass or kick to snare, energy share (%) of total signal power, loudness rank ordering, anchor-relative loudness referenced to a single source such as the vocals or drum bus, per-stem delta (dB) between the mix and the reference.
  * PI4 (advanced): Separate mid-range pitched instruments such as guitar, piano, and horns from each other.
  * PI5 (advanced): Remove artifacts left over from stem separation in all sources.

* **Objective:** Instrument Loudness Comparison
  * PI1 (basic): Compare loudness across sources just by looking at peak amplitude.
  * PI2 (basic): Incorporate further loudness parameters, such as integrated LUFS and momentary LUFS
  * PI3 (expected): Compare relative loudness between reference track and current mix, using metrics such as peak amplitude (dBTP), integrated LUFS, and momentary LUFS.
  * PI4 (expected): Break down reference and mix into relevant stems and compare loudness parameters with those.
  * PI5 (advanced): Apply loudness compensation to create a fairer comparison between elements in the reference and elements in the user mix (matching integrated LUFS between both tracks).

## Related Work

1. deanturpin. *stems*. GitHub, [github.com/deanturpin/stems](https://github.com/deanturpin/stems). Accessed 19 Oct. 2026.
2. De Man, Brecht, and Joshua D. Reiss. “The Mix Evaluation Dataset.” *Proceedings of the 20th International Conference on Digital Audio Effects (DAFx-17)*, 2017.
3. Emergent Mind. “MoisesDB.” Emergent Mind, [www.emergentmind.com/topics/moisesdb](https://www.emergentmind.com/topics/moisesdb). Accessed 19 Oct. 2026.
4. JUCE. *JUCE: Cross-Platform C++ Framework for Audio Applications*. Version 8, PACE Anti-Piracy, 2024, [juce.com](https://juce.com).
5. LALAL.AI. “LALAL.AI API Documentation.” LALAL.AI, [www.lalal.ai/api/v1/docs](https://www.lalal.ai/api/v1/docs). Accessed 19 Oct. 2026.
6. Mezza, Alessandro Ilic, et al. *StemGMD: A Large-Scale Audio Dataset of Isolated Drum Stems for Deep Drums Demixing - Part 1*. Version 1.0.0, Zenodo, 24 Apr. 2023, [doi.org/10.5281/zenodo.7860223](https://doi.org/10.5281/zenodo.7860223).
7. Moffat, David, and Mark B. Sandler. “Approaches in Intelligent Music Production.” *Arts*, vol. 8, no. 4, MDPI, 2019.
8. Mourgela, Angeliki, et al. “Exploring Trends in Audio Mixes and Masters: Insights from a Dataset Analysis.” *arXiv*, Dec. 2024, [arxiv.org/abs/2412.03373](https://arxiv.org/abs/2412.03373).
9. Pereira, Igor, et al. “MoisesDB: A Dataset for Source Separation beyond 4-Stems.” *arXiv*, 29 July 2023, [arxiv.org/abs/2307.15913](https://arxiv.org/abs/2307.15913).
10. Rapidly Labs. *rapidly-sdk*. GitHub, [github.com/rapidly-labs/rapidly-sdk](https://github.com/rapidly-labs/rapidly-sdk). Accessed 19 Oct. 2026.
11. Reiss, Joshua D., and Øyvind Brandtsegg. “Applications of Cross-Adaptive Audio Effects: Automatic Mixing, Live Performance and Everything in Between.” *Frontiers in Digital Humanities*, vol. 5, 2018, article 17.
12. Vanka, Soumya Sai, et al. “Adoption of AI Technology in the Music Mixing Workflow: An Investigation.” *arXiv*, Apr. 2023, [arxiv.org/abs/2304.03407](https://arxiv.org/abs/2304.03407).
13. Vanka, Soumya Sai, et al. “The Role of Communication and Reference Songs in the Mixing Process: Insights from Professional Mix Engineers.” *arXiv*, Sept. 2023, [arxiv.org/abs/2309.03404](https://arxiv.org/abs/2309.03404).
14. Yee-King, Matthew John. *Build AI-Enhanced Audio Plugins with C++*. CRC Press, 2024.
15. Yee-King, Matthew, and Mark d’Inverno. “Strategies for Building AI-Enhanced Audio Software with Impact.” 2024.
