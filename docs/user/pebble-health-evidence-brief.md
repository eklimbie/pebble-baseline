# Evidence Brief: Meaningful Health Metrics and Psychologically Safe Self-Tracking (Pebble Health App)

## 0. Provenance, version and maintenance

| | |
|---|---|
| **Version** | 1.2 (altitude added; see §0.4) |
| **Research date** | 7 December 2026; §3.17 (altitude) 11 December 2026 |
| **Prepared by** | Claude (Anthropic), using an automated literature research task, for the Pebble health-app project |
| **Literature window** | Searched up to December 2026. Cited work spans 1975–2025, weighted toward 2017–2025 |
| **Target hardware** | Pebble Time 2 (`emery`) as primary target; other Core Devices models secondary |
| **Software baseline** | Pebble C SDK HealthService API (C only: Alloy has no HealthService equivalent). Core's `pebble-watchface-agent-skill` repo was last checked against SDK 4.33.1 / pebble tool 5.0.40 |
| **Next scheduled review** | December 2027, or earlier when one of the triggers in §0.2 occurs |

### 0.1 Assumptions this version depends on

The sensor list in §1 and the "Pebble: yes / approximate / no" verdicts in §3 assume the following app-accessible data:

- **Available:** daily and per-minute steps; active seconds; walked distance; resting and active kcal estimates; sleep and "restful sleep" sessions; auto-detected walk, run and open-workout sessions; heart rate in BPM at the default periodic sampling, with an API call to request faster sampling during workouts; per-minute vector magnitude (movement intensity), wrist orientation and coarse ambient light level.
- **Not available to apps:** SpO2, HRV / beat-to-beat (RR) intervals, skin temperature, on-watch GPS, raw optical sensor data, barometric pressure or altitude (the SDK 4.44 headers have no such API; checked 11 December 2026).

These assumptions come from the classic HealthService API surface (SDK 4.x). They were **not re-verified against the SDK 4.33.x documentation or the current PebbleOS source** when this brief was written. Verify them before building (§0.3, step 1). HR metrics only exist on models with an HR sensor; check `health_service_metric_accessible()` per metric and per model.

**Known weaknesses of v1.1**

- No peer-reviewed validation of Pebble steps, sleep or optical HR was found (§7, item 8).
- Ding et al. (2025) contains internal inconsistencies noted in §3.1. Re-check against the published erratum, if one appears.

### 0.2 When to update (triggers)

**Science**

- A new meta-analysis, umbrella review or guideline for a core metric (steps, sleep duration, sleep regularity, resting HR, sedentary time). Examples: a WHO physical-activity guideline update that sets step targets; an AASM, NSF or AHA update on sleep or heart rate.
- Independent replication outside UK Biobank, or an intervention trial, for **sleep regularity** or **light exposure**. These two metrics are the most likely to change tier.
- Peak-30 cadence studies that resolve the steps-versus-intensity question (§7, item 1).
- Field RCTs on tracker design: adaptive goals, streak repair, weekly versus daily dashboards, notification policies.
- Prevalence data from validated orthosomnia or tracking-anxiety scales.
- Outcome-anchored norms for wearable nightly resting HR (§7, item 6).
- Peer-reviewed wearable studies of nightly resting HR or sleep at altitude, especially of how long the HR rise lasts during a stay and after descent (§3.17, §7 item 9).

**Pebble hardware and software**

- Every Pebble SDK release: check the changelog for new `HealthMetric` values, new `HealthActivity` types, changes to `HealthMinuteData`, HR sampling behaviour, or on-watch history retention.
- A new Pebble model or sensor (SpO2, beat-to-beat intervals for HRV, skin temperature, on-watch GPS). This would bring metrics from §4 into scope. A barometer or an altitude API would let the app recognise nights at altitude (§3.17).
- PebbleOS changes to the activity or sleep algorithms. These change what "sleep" and "restful sleep" mean and can make old and new data incomparable.
- Any published validation study of a Pebble model.

**Calendar**

- At least one full review per year, even when no trigger has fired.

### 0.3 How to update

1. **Re-check capabilities.** Read the SDK changelog (https://developer.repebble.com/sdk/changelogs) and the current HealthService reference (find it via https://developer.repebble.com/llms.txt). In the PebbleOS source (https://github.com/coredevices/PebbleOS), check the `HealthMetric` enum and the sensor drivers (search for terms such as `spo2`, `hrv`, `rr_interval`, `temperature`, `pressure`, `altitude`). On the watch, call `health_service_metric_accessible()` for each metric. Update §0.1 and every "Pebble:" verdict in §3 and §4.
2. **Re-search the literature, metric by metric.** Start from the newest systematic reviews and guidelines. The fastest way to find what has superseded this brief is to look at work citing its anchor papers: Ding et al. 2025 (steps), Windred et al. 2024 *Sleep* (regularity) and 2024 *PNAS* (light), Zhang et al. 2016 (resting HR), Ekelund et al. 2019 (sedentary time), Chinoy et al. 2021 (sleep staging), Ferguson et al. 2022 (tracker effects), Etkin 2016 and Silverman & Barasch 2023 (motivation and streaks), Gavriloff et al. 2018 (sleep feedback), Latshang et al. 2013 and Siebenmann et al. 2017 (altitude).
3. **Re-grade with the same four evidence levels** (§1), so versions stay comparable.
4. **Re-apply the tier rule.** It is derived from how the v1.0 tiers were assigned:
   - **Core:** outcome evidence Moderate or stronger, AND Pebble measurement Fair or better, AND the metric adds information that no other core metric already captures (this is why MVPA is Context: it overlaps with steps and cadence), AND its psychological risks can be mitigated by design.
   - **Context:** one of those conditions is weaker, but the metric helps interpret a core metric.
   - **Low-value / omit:** measurement is Poor, OR there is no outcome validation, OR the psychological risk outweighs the value.
   - The mental-health safeguards in §6 are only relaxed on the basis of RCT evidence, never on engagement data alone.
5. **Propagate changes.** When a metric changes tier or evidence level, update the §2 table, the metric's "Implication for the app" line and §7. Then make the matching change in the app (default on/off, wording, goal logic).
6. **Keep references primary.** Link to the paper itself, its PubMed/PMC record, its DOI or an author manuscript, never to a news write-up, press release or blog. When adding or replacing a link, check that the paper actually supports the sentence: in v1.1, checking the primary papers turned up claims that did not match their sources (see the changelog).
7. **Record the change.** Bump the version (minor for re-grades or new citations, major for a tier change or new hardware capability) and add a row to the changelog below.

**Suggested prompt for a future update session**

> Update `pebble-health-evidence-brief.md` (currently v1.2, dated 2026-12-11). Follow §0.3 step by step. Only change a claim when you find newer or better evidence, cite primary sources with DOIs, keep the four evidence levels and the tier rule, and list every change in the changelog with its reason.

### 0.4 Changelog

| Version | Date | Change |
|---|---|---|
| 1.0 | 2026-12-07 | Initial brief from an automated literature research task. Pebble API assumptions taken from the classic HealthService API, not re-verified against SDK 4.33.x. |
| 1.1 | 2026-12-07 | Replaced 20 secondary-source links (news, press releases, blogs, commercial sites, slides) with primary sources, upgraded [25] to the open-access paper, and added two missing references: [68] Levinson et al. 2017 for a direct quote in §5.4, and [69] Kahawage et al. 2020. Corrections found while checking the primary papers: (1) Paluch et al. 2022 did find peak-30 cadence associated with lower mortality after adjusting for total steps; only minutes above cadence thresholds were not (§3.1, §3.2, §7). (2) The insomnia sleep/wake figures in §3.9 come from Kahawage et al. 2020, not Chinoy et al. 2021; exact values added. (3) Ferguson et al. 2022 pooled 39 systematic reviews; "nearly 400 studies" was a press-release figure (§5.1). (4) The "what-the-hell effect" link in §5.2 is now worded as a resemblance, with its actual origin (Herman & Mack 1975), rather than as something Silverman & Barasch tested. No evidence level or tier changed. |
| 1.2 | 2026-12-11 | Added §3.17 on how altitude affects the metrics, with references [70]–[82]. Resting HR rises at altitude, caused by hypoxia, and the watch cannot detect altitude. Sleep duration and its actigraphy estimate barely change. HR-based intensity and fitness estimates are confounded. Hiking poles may halve wrist step counts (conference abstract only). Cross-references added in §3.5, §3.6, §3.7 and §3.9. §3.5's suggested neutral wording now names altitude. Also added: §7 item 9, an altitude trigger and a barometer trigger in §0.2, altitude anchor papers in §0.3, and barometric pressure or altitude as not available to apps in §0.1 (no such API in the SDK 4.44 headers). §8 notes that no outcome study analysed results by altitude of residence. The literature span in the header now reads 1975–2025 (Herman & Mack 1975 was cited since v1.1). No evidence level or tier changed. |

---

Build the app around four metrics with strong outcome evidence that the Pebble can measure acceptably: daily steps, sleep duration with sleep regularity, resting heart rate as a personal trend, and sedentary time. Then add a short list of secondary context metrics. Leave out calories and sleep stages, or keep them out of the way, because the wrist measures them badly and they carry the most psychological risk. Show weekly trends against the user's own baseline rather than daily pass/fail scores.

## TL;DR

- **Build around:** daily steps (benefit flattens at roughly 5,000–8,000 steps/day, with a reasonable target around 7,000), sleep duration plus sleep regularity, nightly resting heart rate as a within-person trend, and sedentary time and movement. All four have large-cohort or meta-analytic outcome evidence and are measured acceptably by a wrist accelerometer plus optical HR. Peak-30 cadence, light exposure and MVPA minutes are useful context but less settled.
- **De-emphasise or omit:** calorie estimates (no consumer brand meets accuracy standards), "deep/restful sleep" and staging (Chinoy et al. 2021 tested seven devices against polysomnography and concluded that "consumer devices perform only at a medium level for correctly detecting PSG sleep stages", and the Pebble's accelerometer-based "restful sleep" is unvalidated), composite "readiness" scores (proprietary, no outcome validation, and they need HRV, which the Pebble lacks), and rigid streaks.
- **Mental-health rules:** in Ferguson et al.'s 2022 umbrella review (Lancet Digital Health), trackers raised physical activity by SMD 0.3–0.6, about 1,800 extra steps/day. However, measurement can reduce enjoyment, broken streaks reduce later engagement, negative sleep feedback worsens how people feel the next day regardless of how they actually slept, and fitness or calorie tracking is linked to disordered eating in vulnerable users. Use adaptive personal goals, ranges, weekly framing, streak repair, quiet notifications, honest uncertainty, and opt-in for sensitive metrics.

---

## 1. Purpose and how to use this document

This document is the evidence base and design brief for a Claude Code session building a health app for the Core Devices Pebble (e.g., Pebble Time 2: wrist optical HR, accelerometer, ambient light sensor, HealthService API). Every metric section ends with an **"Implication for the app"** line that can be turned straight into requirements. Evidence levels used throughout:

- **Strong consensus**: multiple meta-analyses or large cohorts agree, and/or there is an official guideline.
- **Moderate / mostly consistent**: consistent cohort evidence, but limited replication or causal inference.
- **Emerging / mixed**: few studies, conflicting results, or single-cohort findings (often UK Biobank).
- **Weak / speculative**: case reports, expert opinion, cross-sectional data, or industry claims.

Nearly all outcome evidence for these metrics is **observational**. Associations with mortality do not prove that changing the metric changes the risk, except where RCTs or mechanistic trials exist (noted where they do).

---

## 2. Executive summary

### Tiered metric list

| Tier | Metric | Evidence for outcomes | Pebble measurement quality | Role in app |
|---|---|---|---|---|
| **Core** | Daily steps | Strong consensus | Good (steps are the most accurate wearable metric) | Primary activity metric, adaptive goal |
| **Core** | Sleep duration (total sleep time) | Strong consensus (≥7 h guideline) | Fair (actigraphy overestimates sleep, misses wake) | Weekly average, rounded |
| **Core** | Sleep regularity (SRI / timing consistency) | Moderate, growing quickly | Good for timing; derived from sleep/wake | Primary sleep "quality" signal instead of stages |
| **Core** | Resting HR (nightly minimum/low percentile), personal trend | Strong for association (≈9% higher all-cause mortality per 10 bpm) | Good at rest | Long-term trend versus own baseline |
| **Core** | Sedentary time / prolonged sitting bouts | Moderate–strong (accelerometer harmonised meta-analysis) | Good (per-minute vector magnitude) | Daily pattern, gentle movement nudges |
| Context | Brisk cadence minutes / peak-30 cadence | Emerging / mixed | Good (per-minute steps) | Secondary "intensity" view |
| Context | MVPA minutes (WHO 150–300 min/week) | Strong for guideline; device estimate moderate | Moderate (cadence ≥100 spm or HR proxy) | Weekly total, not daily |
| Context | Daylight exposure / light at night | Emerging (one large cohort, strong effects) | Weak–fair (coarse sensor, sleeves cover it) | Optional circadian insight |
| Context | Sleep timing / chronotype / social jetlag | Emerging / mixed | Good | Insight inside the regularity view |
| Context | Overnight HR pattern | Emerging | Fair (sparse sampling) | Supports RHR, illness flag (opt-in) |
| Low-value | Calories burned | Weak usefulness; inaccurate | Poor | Omit or opt-in, hidden by default |
| Low-value | "Deep/restful sleep", sleep stages | Validity poor on consumer devices | Poor (accelerometer only) | Omit, or show only as an unscored "restlessness" description |
| Low-value | HR zones (all-day) | Weak for general health | Poor at default sampling | Only during workouts with high-rate sampling |
| Low-value | Readiness / recovery composite scores | No outcome validation | Not feasible (no HRV) | Omit |
| Low-value | Rigid streaks | Harmful when broken | n/a | Replace with forgiving consistency views |

### Top mental-health design rules (detailed in §6)

1. Personal, adaptive goals expressed as ranges, not fixed universal targets (e.g., 10,000 steps).
2. Weekly trend framing first; daily data on request.
3. No pass/fail daily scores, especially for sleep.
4. Streaks must be forgiving and repairable, or replaced by "X of last 7 days" consistency.
5. Calorie, weight-adjacent and comparison features are opt-in and off by default.
6. Few, user-scheduled, supportive notifications; nothing at night.
7. Display honest precision (rounding, uncertainty labels) and never show metrics the hardware cannot measure validly.
8. Offer "pause tracking" and "hide numbers" modes.

---

## 3. Metric-by-metric evidence

### 3.1 Daily steps — **Strong consensus**

**What it predicts.** Paluch et al. (2022, *Lancet Public Health* 7:e219–28, DOI 10.1016/S2468-2667(21)00302-9) pooled 15 international cohorts (Steps for Health Collaborative). More steps were associated with progressively lower all-cause mortality until a plateau: about **6,000–8,000 steps/day for adults ≥60** and **8,000–10,000 steps/day for adults <60**. After adjusting for total steps, peak-30 cadence remained associated with lower mortality (highest vs lowest quartile HR 0.67, 95% CI 0.50–0.90), but time spent walking at ≥40 or ≥100 steps/min did not (HR 1.12 and 0.86, both non-significant).[1]

Ding et al. (2025, *Lancet Public Health* 10(8):e668–81, DOI 10.1016/S2468-2667(25)00164-1) included 57 studies from 35 cohorts in the review and 31 studies from 24 cohorts in the meta-analyses, with 61,594 to 161,176 participants per outcome. Compared with 2,000 steps/day, **7,000 steps/day** was associated with:
- 47% lower all-cause mortality (HR 0.53, 95% CI 0.46–0.60; 14 studies; moderate certainty)
- 25% lower CVD incidence (HR 0.75)
- 47% lower CVD mortality (HR 0.53; low certainty)
- 37% lower cancer mortality (HR 0.63)
- 14% lower type 2 diabetes (HR 0.86)
- 38% lower dementia (HR 0.62)
- 22% lower depressive symptoms (HR 0.78)
- 28% lower falls (HR 0.72; very low certainty)
- a non-significant 6% lower cancer incidence[2]

Going from 7,000 to 10,000 steps was associated with a further 10% lower all-cause mortality. For CVD mortality, cancer incidence, type 2 diabetes and falls, steps beyond 7,000 made no statistically significant difference.[2] The authors concluded that "Approximately 7000 steps per day was associated with risk reductions for all outcomes examined and might serve as a practical quantitative public health target."[3]

Curve shape: non-linear with inflection points around 5,000–7,000 steps/day for mortality, CVD incidence, dementia and falls (all-cause mortality inflection at 5,391 steps). Depressive symptoms and type 2 diabetes were linear. All-cause mortality risk "did not plateau for older adults" in Ding's analysis, which is a small tension with Paluch. Ding's paper also contains internal inconsistencies (one table lists the 7,000-step mortality HR as 0.80 against 0.53 elsewhere), and the authors call several outcome analyses "exploratory".[2]

**Causality.** Observational, but consistent and dose-dependent, and supported by RCT evidence that activity improves intermediate outcomes (blood pressure, glycaemia, fitness). Reverse causation (sick people walk less) is a known bias; it was partly addressed by excluding early deaths.

**Modifiability.** High. Tracker interventions increase steps by about 1,800/day on average (Ferguson et al. 2022; see §5).[4]

**Measurement accuracy.** Fuller et al. (2020, *JMIR mHealth uHealth* 8(9):e18694, DOI 10.2196/18694) reviewed 158 publications across nine brands. Commercial wearables are "accurate for measuring steps and heart rate in laboratory-based settings", but accuracy varies by manufacturer and device.[5][6] Wrist devices undercount at slow speeds and during pushing a trolley/stroller, and overcount arm movement (e.g., while driving or gesturing). Pebble step accuracy has not been independently validated in recent literature, so assume typical wrist-accelerometer error of roughly ±10% in free living.

**Implication for the app (Pebble: yes).** Make steps the primary activity metric. Use a **personal adaptive goal** (see §6.1) with an evidence-based **reference band of 7,000–10,000** (≈6,000–8,000 for users ≥60), shown as a range rather than a pass/fail line. Display to the nearest 100 steps (or "≈7.2k"). Emphasise 7-day averages. Communicate that most of the benefit comes from moving out of the very low range (<4,000–5,000), not from chasing 12,000+.

### 3.2 Step cadence / intensity (brisk minutes, peak-30 cadence) — **Emerging / mixed**

**What it predicts.** Del Pozo Cruz et al. (2022, *JAMA Internal Medicine*, DOI 10.1001/jamainternmed.2022.4000; UK Biobank, n≈78,500, mean age 61) found that peak-30 cadence (mean steps/min over the day's 30 highest-cadence minutes, not necessarily consecutive) was associated with lower CVD, cancer and mortality risk beyond total steps.[7] In the dementia analysis (del Pozo Cruz et al. 2022, *JAMA Neurology*, DOI 10.1001/jamaneurol.2022.2672; n=78,430; 866 cases), the "optimal dose" of peak-30 cadence was **112 steps/min (HR 0.38, 95% CI 0.24–0.60)**. Optimal purposeful steps (≥40 spm) were 6,315/day (HR 0.43), and roughly 9,800 total steps/day was associated with about half the risk.[8][9]

A later UK Biobank comparison of ten stepping-intensity metrics (n=65,253; *Med Sci Sports Exerc*) found peak and average daily cadence had similar associations with mortality, while "purposeful cadence" was not associated (HR 0.99). The authors note that intensity metrics are "inconsistent and complex to understand".[10][11]

Conflicts: in Paluch 2022's meta-analysis, peak-30 cadence stayed associated with lower mortality after adjusting for total steps (HR 0.67), but minutes at ≥40 or ≥100 steps/min did not; studies in older women found no association of intensity with mortality after adjusting for total steps.[11][1]

**Thresholds.** About **100 steps/min** is the widely used heuristic for moderate-intensity walking in adults (CADENCE-Adults work by Tudor-Locke and colleagues). It holds at the population level; individual thresholds vary with height and fitness.

**Implication for the app (Pebble: yes, from per-minute steps).** Offer "brisk minutes" (minutes ≥100 spm) and optionally peak-30 cadence as a **secondary** view. Do not set daily cadence goals. Frame it as "you had 18 brisk minutes today" rather than as a score. Peak-30 cadence will fall as people age or get ill; avoid alarming framing.

### 3.3 Moderate-to-vigorous physical activity (MVPA) — **Strong consensus (guideline); moderate for device estimates**

**Guideline.** WHO 2020 (Bull et al., *Br J Sports Med* 54:1451–62): "All adults should undertake 150–300 min of moderate-intensity, or 75–150 min of vigorous-intensity physical activity, or some equivalent combination … per week."[12] Going beyond 300 min of moderate activity gives additional benefit (conditional recommendation).[13] WHO judged the evidence insufficient to set step-count targets.[2]

**Dose-response.** Ekelund et al. (2019, *BMJ* 366:l4570) was a harmonised meta-analysis of accelerometer cohorts.[14] It found steep, non-linear inverse associations between all intensities of activity, including light activity, and mortality.

**Measurement.** Device MVPA depends on algorithm thresholds; cadence-based (≥100 spm) or HR-based (% of age-predicted max) proxies agree only moderately with criterion measures. Non-walking MVPA (cycling, swimming, strength training) is missed by step-based methods.

**Implication for the app (Pebble: approximate).** Show **weekly** MVPA minutes against the 150–300 band. Use brisk-cadence minutes plus auto-detected runs/workouts, and allow manual logging for non-step activities. Label it as an estimate. Do not show daily MVPA as pass/fail; the guideline is weekly by design.

### 3.4 Sedentary time and breaks in prolonged sitting — **Moderate–strong (association); emerging (breaks and outcomes)**

**What it predicts.** In Ekelund et al. (2019, *BMJ*), mortality hazard ratios across quartiles of accelerometer-measured sedentary time were 1.00 (least sedentary), 1.28, 1.71 and **2.63**.[14] Ekelund et al. (2020, *BJSM*; >44,000 participants) found that higher sedentary time is associated with higher mortality mainly in **less active** people; enough MVPA attenuates the risk.[15]

**Breaks.** Laboratory crossover trials show that interrupting sitting every 20–30 min with light walking lowers post-meal glucose and insulin (e.g., Dunstan et al. 2012, *Diabetes Care*). Whether "breaks" add long-term outcome benefit independent of total activity is not established.

**Implication for the app (Pebble: yes, per-minute vector magnitude plus steps).** Show a simple daily timeline of active versus still periods and a count of **long uninterrupted sedentary bouts** (e.g., ≥60 min awake). Offer optional, user-scheduled movement nudges after long bouts, with frequency capped and limited to working hours. Present sedentary information as context to activity, not a separate failure metric.

### 3.5 Resting heart rate (RHR) and its trend — **Strong consensus (association), moderate (as a personal tracking signal)**

**What it predicts.** Zhang et al. (2016, *CMAJ* 188(3):E53) meta-analysed prospective general-population cohorts: the relative risk per **10 bpm higher RHR** was **1.09 (95% CI 1.07–1.12) for all-cause mortality** and 1.08 (1.06–1.10) for cardiovascular mortality. All-cause risk rose roughly linearly from 45 bpm; cardiovascular risk was clearly elevated above about 90 bpm.[16][17] Aune et al. (2017, *Nutr Metab Cardiovasc Dis*) reported 17% higher all-cause mortality per 10 bpm across 87 studies, with linear associations for most outcomes.[18][19][20]

**Modifiability.** RHR falls with aerobic training. Short-term rises track illness, alcohol, poor sleep and stress.

**Measurement.** Wrist optical HR is accurate at rest. Bent et al. (2020, *npj Digital Medicine* 3:18, DOI 10.1038/s41746-020-0226-6; n=53) found that "absolute error during activity was, on average, 30% higher than during rest", and found no statistically significant skin-tone effect, though that conclusion was disputed in a published Matters Arising (Colvonen 2021) on the grounds that the study was underpowered for darker skin tones. The cohort data above used clinic-measured RHR; a wearable **nightly minimum** is systematically lower, so the absolute thresholds do not transfer directly.

**Implication for the app (Pebble: yes).** Define RHR as a robust low percentile (e.g., 5th–10th percentile, or the mean of the lowest 30 min) of overnight minute-HR, not the single lowest reading, which picks up artefacts. Show a **30–90-day trend versus personal baseline**, rounded to the nearest whole bpm. Avoid daily verdicts. Optionally (opt-in), flag sustained elevations (e.g., +5–7 bpm above baseline for ≥3 nights) in neutral language ("often seen with illness, alcohol, short sleep, stress or a stay at altitude"). Altitude raises resting HR, by a few bpm at 2,000–2,600 m and by about 10 bpm at 3,454 m, and the watch cannot detect it (§3.17).

### 3.6 Nocturnal / overnight heart rate — **Emerging**

Overnight HR mostly duplicates RHR for health purposes. Sustained overnight elevations have been used in research to detect influenza-like illness and COVID-19 at population level. These are research signals, not validated individual diagnostics. **Implication:** use overnight HR only to compute RHR and an optional illness/strain flag. A stay at altitude raises overnight HR in the same way (§3.17). At default Pebble sampling (every few to 10 minutes) it is too sparse for finer analysis.

### 3.7 Heart rate recovery and HR-based fitness estimates — **Strong (lab HRR); weak (wearable estimates)**

A meta-analysis of prospective cohorts (Qiu et al. 2017, *J Am Heart Assoc*, DOI 10.1161/JAHA.117.005505) found attenuated heart rate recovery after exercise testing associated with higher cardiovascular events and all-cause mortality.[21] That HRR is measured after standardised maximal or submaximal tests. Free-living "recovery" after a walk is not equivalent. Cardiorespiratory fitness (VO2max) is one of the strongest known mortality predictors (see §4), but consumer VO2max estimates usually require GPS speed plus HR during running, or HRV.

**Implication (Pebble: experimental only).** A crude fitness index, such as HR at a given steady cadence over weeks, is feasible but unvalidated. If built, label it "experimental", show only long-term trends, and never convert it to a VO2max number or age-based "fitness age". Leave out days at altitude: HR at a given pace rises there without any loss of fitness (§3.17).

### 3.8 Time in heart-rate zones — **Weak for general health**

Zones derived from age-predicted maximum HR (220−age) carry large individual error, and wrist optical HR loses accuracy during vigorous and arm-intensive exercise. At the default sampling interval, all-day zone minutes are meaningless. **Implication:** offer zones only inside user-started workouts with high-rate HR sampling, as descriptive information. Do not add them to daily goals.

### 3.9 Sleep duration — **Strong consensus**

**Guideline.** AASM/SRS consensus (Watson et al. 2015, *Sleep* 38(6):843–4; *J Clin Sleep Med* 11(6):591–2): "Adults should sleep 7 or more hours per night on a regular basis to promote optimal health." Regularly sleeping <7 h is associated with weight gain, diabetes, hypertension, heart disease, stroke, depression and increased risk of death. Whether >9 h carries risk is "uncertain" for most people.[22]

**Dose-response.** Cappuccio et al. (2010, *Sleep* 33(5):585–92) pooled 16 studies (27 cohorts; short-sleep analysis n=1,381,324, 112,163 deaths): **short sleep RR 1.12 (1.06–1.18)** and **long sleep RR 1.30 (1.22–1.38)** versus 7–8 h.[23][24] The long-sleep association is widely interpreted as largely reflecting underlying illness (reverse causation). Data were self-reported.[24]

**Causality.** Experimental sleep restriction causally impairs glucose metabolism, mood and cognition. Long-term mortality effects are observational.

**Measurement.** Actigraphy-type devices detect sleep well but wake poorly. In 42 people with insomnia (Kahawage et al. 2020, *J Sleep Res* 29(1):e12931), a consumer tracker (Fitbit Alta HR) and a research actigraph (Actiwatch Spectrum Pro) both had about 96% sleep sensitivity but only **39–45% wake specificity** (Actiwatch 39.1%, Fitbit 44.8%). Both overestimated total sleep time and underestimated wake after sleep onset.[69] In healthy young adults, Chinoy et al. (2021) found the same pattern across seven consumer devices: epoch-by-epoch sensitivity ≥0.93, specificity 0.18–0.54.[25] Expect total sleep time to be overestimated, especially on restless nights and in people with insomnia. Altitude changes neither total sleep time nor the accuracy of wrist actigraphy much (§3.17).

**Implication for the app (Pebble: yes, with known bias).** Show the **7-night average** sleep duration rounded to the nearest 15 min (e.g., "≈7 h 15 m"), with a soft reference band of 7–9 h. Do not show a per-night "sleep score". Show "time in bed" alongside "estimated sleep" so users understand the bias.

### 3.10 Sleep regularity / consistency — **Moderate, rapidly strengthening**

**What it predicts.** Windred et al. (2024, *Sleep* 47(1):zsad253, DOI 10.1093/sleep/zsad253) calculated the Sleep Regularity Index (SRI) from >10 million hours of accelerometry in 60,977 UK Biobank participants (median SRI 81). Higher SRI was monotonically associated with lower all-cause mortality, and **sleep regularity was a stronger predictor of mortality than sleep duration**.[26][27][28] A separate UK Biobank analysis (eLife 2023, n=88,975) also found irregular sleep-wake patterns associated with higher all-cause, CVD and cancer mortality. The SRI is the probability of being in the same state (asleep/awake) at any two time points 24 h apart, scaled 0–100.[29]

**Caveats.** UK Biobank participants are older, healthier and less diverse than the general population, and the accelerometer participation rate was low.[30][31] Both studies come from the same cohort, so independent replication is still accumulating.

**Implication for the app (Pebble: yes).** Make **regularity the primary sleep-quality signal** in place of stages. Compute SRI (or a simpler proxy: SD of sleep midpoint and of wake time over 7–14 days). Show it as "your sleep timing consistency this week" with a trend, and tie suggestions to a consistent wake time. Use plain bands (e.g., "very consistent / fairly consistent / variable") rather than a decimal score.

### 3.11 Sleep timing, chronotype and social jetlag — **Emerging / mixed**

Evening chronotype has been associated with higher morbidity and modestly higher mortality in UK Biobank (Knutson & von Schantz 2018, *Chronobiology International*). Social jetlag (the difference between workday and free-day sleep midpoint) is associated with adverse metabolic markers in cross-sectional work, but causal evidence is thin and chronotype is partly genetic. **Implication:** show weekday-versus-weekend sleep midpoint shift as an insight within the regularity view. Do not label late chronotypes as unhealthy.

### 3.12 "Deep/restful sleep" and sleep staging — **Weak validity on consumer devices; recommend omit**

Chinoy et al. (2021, *Sleep* 44(5):zsaa291) compared seven consumer sleep trackers with polysomnography. The devices detected sleep versus wake well, but for individual stages consumer devices perform only "at a medium level", and deep sleep was frequently misestimated (overestimated across devices).[32][33][25] Newer multisensor devices use PPG-derived HR/HRV for staging. The Pebble's "restful sleep" sessions are accelerometer-only (periods of low movement), which is not physiological deep (N3) sleep. A field comparison of four validated consumer trackers found differences of up to an average of **1 h 36 min** per night between devices for duration or stages.[33]

**Implication (Pebble: not validly measurable).** Do not label any period "deep sleep". If restful/restless information is shown at all, call it "restlessness (movement during sleep)", unscored and unranked. This also removes a major orthosomnia trigger (§5.3).

### 3.13 Daytime light exposure and light at night — **Emerging (single large cohort, large effects)**

Windred et al. (2024, *PNAS* 121(43):e2405924121, DOI 10.1073/pnas.2405924121) analysed 13 million hours of wrist light-sensor data from 88,905 UK Biobank participants, with 3,750 deaths over a mean of 8.0 years. Compared with people in darker environments (0–50th percentile), those with the brightest nights (90–100th percentile) had **aHR 1.21–1.34** for all-cause mortality, and those with the brightest days had **aHR 0.66–0.83**. Associations were strongest for cardiometabolic mortality.[34][35][36] Experimental circadian science (light at night suppresses melatonin and shifts the clock) gives biological plausibility, but the outcome evidence is observational and mostly from one cohort.

**Measurement.** The Pebble's ambient light sensor has about five coarse levels and is covered by sleeves. Light is sampled at the wrist, not the eye.

**Implication (Pebble: approximate).** Optional "Light" insight: minutes of bright light before noon, and whether the light sensor recorded light during detected sleep. Use categorical language ("bright mornings 3 of 7 days"), with a sleeve/occlusion caveat. No scores.

### 3.14 Calories burned (active/resting kcal) — **Inaccurate; low value; psychologically risky**

Fuller et al. (2020): "For energy expenditure, no brand was accurate."[37] Shcherbina et al. (2017, *J Pers Med* 7(2):3) found that none of seven wrist devices estimated energy expenditure within acceptable error, while HR error was low for most devices. Calorie counting and fitness tracking are associated with eating-disorder symptoms in vulnerable users (§5.4).

**Implication (Pebble: estimable but not worth showing).** **Omit by default.** If included, put it behind an explicit opt-in with a "rough estimate, ±30% or worse" label, never pair it with food or weight, and never present it as "calories earned".

### 3.15 Composite "readiness/recovery" scores — **Weak / speculative**

Commercial readiness scores (Oura, WHOOP, Garmin Body Battery and others) are proprietary weighted combinations, mostly built on HRV, RHR and sleep. They have no peer-reviewed validation against health outcomes, and algorithm updates change scores retroactively. A Pebble version would lack HRV, the main input. **Implication:** do not build one. If a summary is wanted, use a plain-language weekly narrative ("You slept more consistently and walked a bit more than your usual"), not a number.

### 3.16 Activity streaks and daily goals — see §5.2 and §6.3

Goal setting combined with self-monitoring is effective; rigid streaks and fixed universal goals have documented downsides.

### 3.17 Altitude and the metrics above — **Strong consensus (resting HR rises on arrival); Moderate (sleep duration barely changes); Emerging / mixed (how long the rise lasts)**

Altitude is not a metric. It is a condition that changes some of the metrics above. The effects are measurable at rest from about 1,600 m, where oxygen saturation falls and periodic breathing during sleep increases.[70][77] They grow with altitude and with the length of the stay, and they vary widely between people ("responders" and "non-responders").[81]

**Resting heart rate.** Arriving at altitude raises resting HR, and lack of oxygen is the cause:

- In 51 healthy young men, two days at 2,590 m raised HR by a mean of up to 3.3 bpm compared with 490 m (the larger of the two days' differences; SpO2 91% vs 96%).[74]
- In 24 lowlanders with COPD, median HR on the first night at 2,048 m was 82 bpm, against 73 bpm at 490 m. Oxygen during the night lowered it to 78 bpm.[75]
- At high altitude the rise lasts at least two weeks. In seven lowlanders, resting HR was 74 bpm after 15–18 days at 3,454 m, against 64 bpm at sea level, mainly through reduced parasympathetic activity.[76] Whether HR returns to baseline during a longer stay is unsettled: a figure in the AHA scientific statement on exercise at altitude (reprinted from Baggish et al. 2014) shows HR, with cardiac output and stroke volume, falling to or below sea-level values with sustained exposure.[77]
- No peer-reviewed study of consumer-wearable nightly RHR at altitude was found, nor of how quickly nightly RHR returns to baseline after descent. Industry analyses of consumer-wearable data exist, but they are not peer-reviewed and are not used here.

**Sleep.** Altitude changes how people sleep more than how long they sleep:

- At 1,630 m and 2,590 m (51 healthy men, polysomnography), periodic breathing increased (median apnoea-hypopnoea index 4.6/h at 490 m, 13.1/h on the first night at 2,590 m) and slow-wave sleep fell (21% vs 24% on the first night at 2,590 m). Sleep efficiency and wake after sleep onset did not change significantly, and breathing improved on the second night.[70] Median total sleep time ranged only from 397 to 408 min across the three altitudes.[71]
- At 4,559 m (14 mountaineers), total sleep time was not significantly different from 490 m (377–456 min over four nights, against 451 min), but slow-wave and REM sleep were reduced and arousals were more common.[72]
- Lowlanders often report poor sleep in their first nights at high altitude; studies disagree on whether arousals increase.[73]
- Wrist actigraphy stays accurate for sleep duration at altitude. Against polysomnography in the same 51 men (nights at 490–2,590 m), the mean bias of two wrist devices was +1 and −7 min, with limits of agreement of ±51–60 min for one night and ±31–38 min for a five-night mean.[71] At 4,559 m it was 5 ± 35 min.[72] These were research actigraphs; the Pebble's algorithm has not been tested at altitude (nor elsewhere, §7 item 8).
- No study of sleep regularity at altitude was found.

**Steps, still time and cadence.** Air pressure does not affect how an accelerometer counts steps, and no study of wrist step counting at altitude was found. Hiking poles are a measurement problem on mountain trips: in a conference abstract (10 adults, Garmin watches, about 10 minutes per condition), a watch on a wrist holding a pole undercounted steps by 50–57% (weak evidence).[82] Otherwise a mountain trip changes what people do, and these metrics record that, as they should.

**HR-based intensity and fitness.** Aerobic capacity falls with altitude: VO2max by about 1% per 100 m above 1,500 m,[77] and in endurance athletes linearly by 6.3% per 1,000 m between 300 m and 2,800 m.[78] The same walk is then a harder effort, so HR-based intensity (MVPA from HR, §3.3; zones, §3.8) reads higher, and an HR-at-cadence fitness index (§3.7) reads lower, without any change in fitness.

**Altitude sickness.** Acute mountain sickness is defined by symptoms (the Lake Louise score). Overnight SpO2 measures differ between people who develop it and people who do not,[79] but the Pebble cannot measure SpO2, and nocturnal HRV failed to predict it in a field study.[80] No study was found that validated nightly HR alone for detecting it.

**Implication for the app (Pebble: cannot detect altitude).** The SDK has no pressure or altitude API and the watch has no GPS (§0.1), so the app cannot tell a night at altitude from any other night. The phone's location could supply altitude, but only by collecting location data.

- **Resting HR:** a rise of a few bpm, as at 2,000–2,600 m, can already push the 7-night value above the personal baseline. The 10 bpm reported at 3,454 m exceeds the +5–7 bpm elevation flag (§3.5). Name altitude among the flag's neutral causes. Nights from a long stay also enter the baseline window after return. A user-set "away" mark that keeps such nights out of the baseline and the flag is the only reliable separation on this hardware.
- **Sleep:** keep sleep duration as it is at altitude. The changes altitude does cause (less slow-wave sleep, periodic breathing) are not measurable on the Pebble, and the app shows no stages (§3.12). Add no altitude-specific sleep messages: first nights at altitude often feel poor, and negative feedback makes people feel worse (§5.3).
- **Steps:** the accuracy information can name hiking poles next to pushing a trolley (§3.1).
- **HR-based fitness or intensity:** leave out days at altitude, or do not build these (§3.7).
- Never suggest that the app detects altitude sickness.

---

## 4. High-value metrics out of reach of this hardware

| Metric | Evidence strength | Why it matters | Pebble status |
|---|---|---|---|
| **Cardiorespiratory fitness (VO2max)** | Strong consensus. Kodama et al. (2009, *JAMA*; 33 studies) found a pooled all-cause mortality RR of 0.87 (95% CI 0.84–0.90) per 1-MET higher fitness, and fitness is among the strongest single predictors in cohort data | Arguably the most prognostic modifiable metric | Not measurable; only crude unvalidated proxies (§3.7) |
| **Blood pressure** | Strong consensus (major modifiable CVD risk factor; RCT-proven treatment benefit) | Highest-yield cardiovascular number | Not measurable; suggest periodic cuff measurement and manual entry |
| **HRV** | Moderate for association (low HRV predicts CVD events in cohorts); weak as a consumer daily tracking target | Stress/recovery research signal; drives readiness scores | Not measurable (no beat-to-beat intervals) |
| **SpO2 / nocturnal desaturation** | Strong clinical relevance for sleep apnoea screening; consumer accuracy variable | Undiagnosed sleep apnoea is common and treatable | Not measurable |
| **Skin temperature** | Emerging (illness, menstrual cycle) | Cycle and illness tracking | Not measurable |

**Implication:** say in the app (e.g., in an "About these metrics" screen) that fitness and blood pressure are important and not measured, and offer manual entry for blood pressure if desired.

---

## 5. Mental impact of tracking

### 5.1 Effects on activity: real, moderate, and they fade — **Strong consensus (short-term), moderate (long-term)**

Ferguson et al. (2022, *Lancet Digital Health* 4:e615–26, DOI 10.1016/S2589-7500(22)00111-X), an umbrella review of 39 systematic reviews and meta-analyses covering 163,992 participants, found trackers improved physical activity (SMD **0.3–0.6**), body composition and fitness. This is roughly equivalent to **~1,800 extra steps/day, ~40 min more walking/day and ~1 kg lower body weight**.[38][4] Effects on blood pressure, cholesterol, HbA1c, quality of life and pain were small and often non-significant.[39] Effects are largest in the first months and tend to decay, as the static-goal arm in Adams et al. (2017) shows (§6.1). Abandonment is common; frequently cited figures that about a third of users stop within months come from industry surveys, not peer-reviewed cohorts (weak evidence).

**Design meaning:** expect a novelty peak and decline. Design for long-term, low-burden use and graceful lapses, not maximum early engagement.

### 5.2 Motivation, enjoyment and streaks — **Moderate (experimental, mostly short-term)**

- **Measurement can reduce enjoyment.** Etkin (2016, *Journal of Consumer Research* 42(6):967–84, DOI 10.1093/jcr/ucv095) ran six experiments showing that measurement increases how much people do (walk, read) but reduces how much they enjoy it, by turning activities into output-focused "work". This lowered continued engagement and subjective well-being, including among people who chose to be measured.[40][41][42] Limitation: lab and short field tasks, not long-term personal goals.[43]
- **Self-determination needs can fall.** Kerner & Goodyear (2017, *American Journal of Health Education* 48(5):287–97; n=100 adolescents, 8 weeks with Fitbit) found significant declines in competence, autonomy, relatedness and autonomous motivation, and increased amotivation.[44][45][46] Focus groups pointed to pressure and guilt from predetermined goals (10,000 steps) and competition.[47][44] Limitation: uncontrolled pre-post design in adolescents.[48]
- **Broken streaks reduce later engagement.** Silverman & Barasch (2023, *Journal of Consumer Research* 49(6):1095–117, DOI 10.1093/jcr/ucac029) ran seven studies showing that highlighting an intact streak increases subsequent engagement compared with highlighting a broken one. The effect depends only on how behaviour is represented in the log, not on actual past behaviour. The cost is **amplified when people blame themselves** for the break and **reduced when the streak can be repaired**.[49][50] The pattern resembles the "what-the-hell effect" from dieting research. Herman & Mack (1975) found that restrained eaters who had broken their diet ate more afterwards, not less; Polivy and Herman later called this disinhibition the "what-the-hell effect". Silverman & Barasch did not test that mechanism directly.[51][52]

### 5.3 Sleep tracking, orthosomnia and nocebo feedback — **Moderate (experimental nocebo), weak (orthosomnia prevalence)**

- **Orthosomnia.** Baron et al. (2017, *J Clin Sleep Med* 13(2):351–4) described three clinical cases of a "perfectionistic quest for the ideal sleep" driven by tracker data. Patients trusted the tracker over normal polysomnography and spent extra time in bed chasing numbers, which worsened insomnia.[53][54] It is a case series, not a prevalence estimate; validated measures (e.g., the Bergen Orthosomnia Scale, Guldbrandsen et al. 2025) are only now appearing.[55]
- **Feedback alone changes how people feel.** Gavriloff et al. (2018, *J Sleep Res* 27:e12726, DOI 10.1111/jsr.12726) randomised 63 people with insomnia disorder to sham "positive" or "negative" next-day sleep feedback. The negative-feedback group reported worse alertness (d=0.79) and more sleepiness/fatigue (d=0.55), with no change in objective vigilance.[56] **What the tracker says about sleep can create daytime symptoms independently of actual sleep.**[57]
- **Combined with §3.12:** the metric consumer devices measure worst (stages) is also the one most likely to generate negative feedback and preoccupation.

### 5.4 Disordered eating and compulsive exercise — **Moderate signal in vulnerable groups; weak for the general population**

- Simpson & Mazzeo (2017, *Eating Behaviors* 26:89–92; n=493 college students; cross-sectional) found calorie tracking associated with eating concern and dietary restraint, and **fitness tracking was a unique predictor** of eating-disorder symptoms.[58][59]
- Levinson, Fewell & Brosof (2017, *Eating Behaviors* 27:14–16; n=105 people with an eating disorder) found that "a substantial percentage (~75%) of participants used My Fitness Pal and that 73% of these users perceived the app as contributing to their eating disorder."[68]
- Berry et al. (2024, *International Journal of Eating Disorders*), an 8-week longitudinal study of college women, found "scant support" for fitness-app use increasing eating-disorder symptoms in most users. Risk appears to concentrate among people with existing vulnerability (trait eating-disorder risk, appearance-based motives).[60]

### 5.5 Health anxiety — **Weak–moderate**

Most of the evidence that health tracking fuels anxiety in already-anxious users comes from clinical reports (orthosomnia, anxiety after cardiac alerts) and cross-sectional surveys. The mechanism (alerts and ambiguous numbers raise symptom monitoring) fits the established cognitive model of health anxiety. Most users are not harmed.

### 5.6 Who benefits and who is vulnerable

| Benefits most | More vulnerable |
|---|---|
| Inactive adults starting from a low baseline (largest absolute gains in steps and risk reduction) | Current or past eating disorders; appearance-motivated exercisers |
| People with a specific, self-chosen goal | Insomnia or sleep anxiety (nocebo, orthosomnia) |
| People who use data for reflection rather than judgement | Health anxiety; perfectionism (all-or-nothing reaction to missed goals) |
| Clinical populations with supervised programmes | Adolescents (motivation declines under fixed goals and competition) |

### 5.7 Where consensus exists vs not

- **Consensus:** trackers increase activity modestly in the short-to-medium term; effects decay; sleep-stage data are unreliable; feedback about sleep shapes how people feel.
- **Mixed / immature:** long-term effects on intrinsic motivation outside the lab; the prevalence of orthosomnia; whether tracking *causes* disordered eating or attracts at-risk users; real-world effects of streak repair; the net mental-health effect across the general population.

---

## 6. Design principles

### 6.1 Adaptive, personal goals expressed as ranges — **Moderate (RCTs)**

Adams et al. (2017, *BMC Public Health*, 4-month 2×2 factorial RCT) compared adaptive goals with a static 10,000-step goal. The static group rose faster at first (+2,630 vs +2,149 steps/day), but the adaptive group declined less than half as fast (−7.7 vs −18.3 steps/day each day), so adaptive goals came out ahead by the end of the study. Their algorithm set the goal at the **60th percentile of the previous ~9–10 days**, so a user maintaining current activity meets it on about 40% of days.[61][62][63][64] Zhou et al. (2018, *JMIR mHealth uHealth*) found machine-learning personalised goals outperformed a steady 10,000-step goal.[65] Fixed universal targets for adolescents were linked to pressure and reduced autonomy (Kerner & Goodyear 2017).[47][44]

**Build:** goal = rolling percentile of the user's own recent days, capped by the evidence band (§3.1). Show it as a soft range ("today's target zone: 6.5–7.5k"). Allow the user to set or override the goal (autonomy). Include rest days.

### 6.2 Weekly, self-referenced trends over daily scores — **Plausible, partly supported**

Guidelines are weekly (WHO MVPA), sleep metrics are noisy night to night (Chinoy 2021; the 1 h 36 min between-device spread), and daily negative feedback produces nocebo effects (Gavriloff 2018). There is no RCT directly comparing weekly versus daily dashboards. **Build:** the default view is the 7-day average plus a 4–12-week trend compared with the user's own baseline. Population norms appear only as wide reference bands. No leaderboards.

### 6.3 Forgiving consistency instead of rigid streaks — **Moderate (experimental)**

Silverman & Barasch (2023): broken streaks reduce engagement, especially when self-attributed, and repair reduces the harm.[49][66] Lally et al. (2010, *European Journal of Social Psychology*): missing a single opportunity did not materially affect habit formation (median about 66 days to automaticity, with wide variation).[67] **Build:** show "active on 5 of the last 7 days" rather than consecutive-day counts. If streaks exist, allow automatic "rest day" tokens and repair, and attribute breaks neutrally ("busy day").

### 6.4 Self-monitoring plus goal setting and review, not monitoring alone — **Strong (BCT literature)**

Michie et al. (2009, *Health Psychology*) found that interventions combining self-monitoring with at least one other self-regulation technique (goal setting, feedback, review of goals) were most effective. The BCT Taxonomy v1 (Michie et al. 2013, 93 techniques) gives the vocabulary. **Build:** self-monitoring (BCT 2.3), goal setting for behaviour (1.1), review of behaviour goals (1.5), feedback on behaviour (2.2), action planning (1.4: "when/where will you walk tomorrow?") and graded tasks (8.7, adaptive goals).

### 6.5 Minimal, user-controlled notifications — **Plausible; emerging (JITAI research)**

Micro-randomised trials (e.g., HeartSteps, Klasnja et al. 2019, *Annals of Behavioral Medicine*) show contextually timed activity suggestions can raise short-term steps, but the effect decayed over weeks, consistent with habituation. There is no strong evidence that frequent notifications improve long-term outcomes; they impose burden. **Build:** off by default except for a weekly summary. Optional sedentary nudges limited to user-set hours and capped per day. No notifications about sleep, no "you missed your goal" messages, and nothing during detected sleep.

### 6.6 Honest precision and uncertainty display — **Plausible-but-unproven (strongly motivated by validation data)**

Accuracy limits: energy expenditure (Fuller 2020; Shcherbina 2017), stages (Chinoy 2021), wake detection (≈40% specificity). The nocebo evidence (Gavriloff 2018) means false precision can harm. **Build:** round steps to the nearest 100, sleep to 15 min, RHR to 1 bpm, and display trends with smoothing. Label estimates ("≈", "estimated"). Do not display metrics that cannot be validly measured (stages, VO2max, readiness). Include a "how accurate is this?" info sheet per metric.

### 6.7 Sensitive metrics opt-in; "hide numbers" and "pause" modes — **Plausible; supported by vulnerable-group evidence**

Given eating-disorder associations (Simpson & Mazzeo 2017; Levinson, Fewell & Brosof 2017) and orthosomnia (Baron 2017): **Build:** calories off by default; no weight or food features in v1. A "sleep data morning lock" option (sleep data visible only in the weekly view). "Pause tracking" with no guilt messaging. "Qualitative mode" showing words and colours instead of numbers.

### 6.8 Reflection-oriented, lapse-tolerant design ("lived informatics") — **Moderate (HCI qualitative)**

HCI work on personal informatics (Li et al. 2010, stage-based model; Rooksby et al. 2014, "Personal tracking as lived informatics"; Epstein et al. 2015, lived informatics model) shows people track for varied, changing reasons, lapse and resume often, and value reflection over perfect data. **Build:** easy resumption after gaps (no broken-history shaming); occasional prompts such as "What made this week more active?"; data export (the user is technical, and this supports autonomy).

### 6.9 Enjoyment-protecting framing — **Emerging**

Etkin (2016) suggests output focus reduces enjoyment. **Build:** allow walks without live counters on the watch face ("just walk" mode, data still logged). Emphasise *how you felt* (optional one-tap mood/energy after a walk) alongside output.

---

## 7. Open questions / where the science is still crystallising

1. **Steps vs intensity:** whether cadence adds independent benefit beyond total steps. UK Biobank analyses say yes. In the Paluch 2022 meta-analysis, peak-30 cadence stayed associated after adjustment but minutes above cadence thresholds did not. Older-women cohorts found no independent association.
2. **Sleep regularity:** largely UK Biobank-derived. Independent cohorts and intervention trials (does *improving* regularity reduce risk?) are pending.
3. **Light exposure:** striking effect sizes from one cohort. Wrist-measured light is a proxy for eye-level exposure, and confounding by lifestyle and shift work is likely.
4. **Long-term tracker effects:** whether benefits persist beyond 12 months, and whether tracking causes motivational harm outside lab paradigms.
5. **Orthosomnia and health-anxiety prevalence:** validated scales are just emerging.
6. **Wearable RHR thresholds:** cohort thresholds come from clinic RHR; outcome-anchored norms for wearable nightly RHR do not yet exist.
7. **Streak repair and forgiving designs:** experimental support exists, but no long-term field RCTs in health apps.
8. **Pebble-specific validation:** no recent peer-reviewed validation of Pebble steps, sleep, or optical HR was found. Consider a personal sanity check (e.g., counting 500 steps manually; comparing RHR with a chest strap) before relying on absolute values.
9. **Altitude:** no peer-reviewed study of consumer-wearable nightly RHR or sleep at altitude was found, nor of how quickly nightly RHR returns to baseline after descent. Whether resting HR returns to baseline during a stay of several weeks is disputed (§3.17).

---

## 8. Caveats

- Most metric-outcome evidence is observational, with residual confounding and reverse causation. UK Biobank accelerometer sub-studies are healthier and less diverse than the general population.
- Effect sizes for mortality are relative risks in populations; they should not be shown to individual users as personal risk predictions.
- Wearable validation studies age quickly as algorithms change; manufacturer-funded validations exist in this field and should be read cautiously.
- No step, sleep or RHR outcome study analysing results by altitude of residence was found, so it is unknown whether the reference bands should differ for people who live at altitude. Personal baselines make this matter less. Short stays at altitude are covered in §3.17.
- This brief does not cover clinical populations (e.g., atrial fibrillation, heart failure), where RHR and HR targets differ and medical guidance takes precedence.

---

## 9. References

Numbered marks in the text point to the sources below. Every entry links to the paper itself, its PubMed/PMC record, its DOI, a repository copy or an author manuscript. Where several numbers point to the same paper, the entry says so.

1. Paluch AE, et al. Daily steps and all-cause mortality: a meta-analysis of 15 international cohorts. *Lancet Public Health* 2022;7(3):e219–28. PubMed: https://pubmed.ncbi.nlm.nih.gov/35247352/
2. Ding D, et al. *Lancet Public Health* 2025;10(8):e668–81 (same paper as [3]). DOI: https://doi.org/10.1016/S2468-2667(25)00164-1
3. The Lancet Public Health, Ding et al. 2025: https://www.thelancet.com/journals/lanpub/article/PIIS2468-2667(25)00164-1/fulltext
4. Ferguson T, et al. Effectiveness of wearable activity trackers to increase physical activity and improve health: a systematic review of systematic reviews and meta-analyses. *Lancet Digit Health* 2022;4(8):e615–26. PubMed: https://pubmed.ncbi.nlm.nih.gov/35868813/
5. Semantic Scholar, Fuller et al. 2020: https://www.semanticscholar.org/paper/Reliability-and-Validity-of-Commercially-Available-Fuller-Colwell/f13a12621f8f90d9a47af73399037959fc469802
6. Memorial University repository, Fuller et al. 2020: https://memorial.scholaris.ca/server/api/core/bitstreams/c0cf70ea-9a49-4318-a7a6-332f3926bd5b/content
7. PMC, del Pozo Cruz et al. 2022 (JAMA Intern Med): https://www.ncbi.nlm.nih.gov/pmc/articles/PMC9468953/
8. del Pozo Cruz B, Ahmadi M, Naismith SL, Stamatakis E. Association of daily step count and intensity with incident dementia in 78 430 adults living in the UK. *JAMA Neurol* 2022;79(10):1059–63. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC9449869/
9. Same paper as [8]. DOI: https://doi.org/10.1001/jamaneurol.2022.2672
10. Ovid, Med Sci Sports Exerc (stepping-intensity metrics): https://www.ovid.com/jnls/acsm-msse/fulltext/10.1249/mss.0000000000003887~does-the-choice-of-stepping-intensity-metric-influence
11. PMC (stepping-intensity metrics): https://www.ncbi.nlm.nih.gov/pmc/articles/PMC12863595/
12. PMC, Bull et al. 2020 (WHO guidelines): https://www.ncbi.nlm.nih.gov/pmc/articles/PMC7719906/
13. NCBI Bookshelf, WHO 2020 guidelines: https://www.ncbi.nlm.nih.gov/sites/books/NBK566048/
14. Semantic Scholar, Ekelund et al. 2019: https://www.semanticscholar.org/paper/Dose-response-associations-between-accelerometry-Ekelund-Tarp/097795ec874596b90225f74ff4e3b8e34e721925
15. ResearchGate, Ekelund et al. 2020: https://www.researchgate.net/publication/347242985_Joint_associations_of_accelerometer-measured_physical_activity_and_sedentary_time_with_all-cause_mortality_a_harmonised_meta-analysis_in_more_than_44_000_middle-aged_and_older_individuals
16. CMAJ, Zhang et al. 2016: https://www.cmaj.ca/content/188/3/E53
17. CMAJ, Zhang et al. 2016 (PDF): https://www.cmaj.ca/content/cmaj/188/3/E53.full.pdf
18. ResearchGate, Aune et al. 2017: https://www.researchgate.net/publication/316344510_Resting_heart_rate_and_the_risk_of_cardiovascular_disease_total_cancer_and_all-cause_mortality_-_A_systematic_review_and_dose-response_meta-analysis_of_prospective_studies
19. ScienceDirect: https://www.sciencedirect.com/science/article/abs/pii/S1050173822000731
20. ScienceDirect, Aune et al. 2017: https://www.sciencedirect.com/science/article/abs/pii/S0939475317300856
21. Journal of the American Heart Association, Qiu et al. 2017: https://www.ahajournals.org/doi/10.1161/jaha.117.005505
22. AASM adult sleep duration consensus: https://aasm.org/resources/pdf/pressroom/adult-sleep-duration-consensus.pdf
23. PMC, Cappuccio et al. 2010: https://ncbi.nlm.nih.gov/pmc/articles/2864873
24. Semantic Scholar, Cappuccio et al. 2010: https://www.semanticscholar.org/paper/Sleep-duration-and-all-cause-mortality:-a-review-of-Cappuccio-D%E2%80%99elia/26bcac1fa60a9b5eaa5be0843fdc1bb7737c7a79
25. Chinoy ED, et al. Performance of seven consumer sleep-tracking devices compared with polysomnography. *Sleep* 2021;44(5):zsaa291. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC8120339/
26. Flinders University, Windred et al. 2024 (Sleep, PDF): https://researchnow-admin.flinders.edu.au/ws/portalfiles/portal/136820007/Windred_Sleep_P2024.pdf
27. Semantic Scholar PDF, Windred et al. 2024: https://pdfs.semanticscholar.org/bad9/1c68078b8de6374aa10c8eb89f9280c62c05.pdf
28. Flinders University, Windred et al. 2024: https://researchnow.flinders.edu.au/en/publications/sleep-regularity-is-a-stronger-predictor-of-mortality-risk-than-s/
29. PMC (eLife 2023 sleep regularity): https://www.ncbi.nlm.nih.gov/pmc/articles/PMC10666928/
30. medRxiv: https://www.medrxiv.org/content/10.1101/2023.04.14.23288550.full.pdf
31. PMC: https://www.ncbi.nlm.nih.gov/pmc/articles/PMC10782489/
32. Same paper as [25]. PubMed: https://pubmed.ncbi.nlm.nih.gov/33378539/
33. Frontiers in Computer Science (field comparison of consumer trackers): https://www.frontiersin.org/journals/computer-science/articles/10.3389/fcomp.2022.971793/full
34. Windred DP, et al. Brighter nights and darker days predict higher mortality risk: a prospective analysis of personal light exposure in >88,000 individuals. *PNAS* 2024;121(43):e2405924121. PubMed: https://pubmed.ncbi.nlm.nih.gov/39405349/
35. Same paper as [34]. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC11513964/
36. UK Biobank publication record, Windred et al. 2024 (PNAS): https://biobank.ndph.ox.ac.uk/crystal/pub.cgi?id=13372
37. PMC, Fuller et al. 2020: https://www.ncbi.nlm.nih.gov/pmc/articles/PMC7509623/
38. Same paper as [4]. DOI: https://doi.org/10.1016/S2589-7500(22)00111-X
39. Google Scholar lookup, Ferguson et al. 2022: https://scholar.google.com/scholar_lookup?doi=10.1016/S2589-7500(22)00111-X&pmid=35868813
40. Semantic Scholar, Etkin 2016: https://www.semanticscholar.org/paper/The-Hidden-Cost-of-Personal-Quantification-Etkin/294959c4ec9778ca7ca002d0c7a4c1ae92191385
41. Journal of Consumer Research, Etkin 2016: https://academic.oup.com/jcr/article-abstract/42/6/967/2358309
42. Same paper as [41]: Etkin J. The hidden cost of personal quantification. *J Consum Res* 2016;42(6):967–84. DOI: https://doi.org/10.1093/jcr/ucv095
43. ResearchGate, Etkin 2016: https://www.researchgate.net/publication/295503681_The_Hidden_Cost_of_Personal_Quantification
44. OSF preprint: https://files.osf.io/v1/resources/r7ym8_v1/providers/osfstorage/5eb9b37ea2199501c25d4d2a?direct=&mode=render
45. Taylor & Francis: https://www.tandfonline.com/doi/full/10.1080/1612197X.2023.2180067
46. Taylor & Francis, Kerner & Goodyear 2017: https://www.tandfonline.com/doi/full/10.1080/19325037.2017.1343161
47. MDPI (IJERPH): https://www.mdpi.com/1660-4601/18/12/6211
48. Mountain Scholar: https://api.mountainscholar.org/server/api/core/bitstreams/55d1e548-3585-424a-9a62-7bc2e2c9b302/content
49. INSEAD, Silverman & Barasch 2023: https://www.insead.edu/faculty-research/publications/journal-articles/or-track-how-broken-streaks-affect-consumer
50. Silverman J, Barasch A. On or off track: how (broken) streaks affect consumer decisions. *J Consum Res* 2023;49(6):1095–117 (same paper as [49]). Author manuscript: https://udspace.udel.edu/items/42ce576b-8e1f-429a-8541-e29e48dbcfbb
51. Herman CP, Mack D. Restrained and unrestrained eating. *J Pers* 1975;43(4):647–60. PubMed: https://pubmed.ncbi.nlm.nih.gov/1206453/
52. Polivy J, Herman CP. Overeating in restrained and unrestrained eaters. *Front Nutr* 2020;7:30 (review of the disinhibition research). PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC7096476/
53. Baron KG, Abbott S, Jao N, Manalo N, Mullen R. Orthosomnia: are some patients taking the quantified self too far? *J Clin Sleep Med* 2017;13(2):351–4. PubMed: https://pubmed.ncbi.nlm.nih.gov/27855740/
54. Same paper as [53]. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC5263088/
55. Guldbrandsen BV, Baron K, Vedaa Ø, Bjorvatn B, Pallesen S. Development of a scale for measuring orthosomnia: the Bergen Orthosomnia Scale (BOS). *Front Sleep* 2025;4. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC12713983/
56. Journal of Sleep Research, Gavriloff et al. 2018: https://onlinelibrary.wiley.com/doi/10.1111/jsr.12726
57. Semantic Scholar, Gavriloff et al. 2018: https://www.semanticscholar.org/paper/Sham-sleep-feedback-delivered-via-actigraphy-biases-Gavriloff-Sheaves/fc298fdfc80f7d30a028a70c20d7156441df360a
58. ScienceDirect, Simpson & Mazzeo 2017: https://www.sciencedirect.com/science/article/abs/pii/S1471015316303646
59. Simpson CC, Mazzeo SE. Calorie counting and fitness tracking technology: associations with eating disorder symptomatology. *Eat Behav* 2017;26:89–92 (same paper as [58]). PubMed: https://pubmed.ncbi.nlm.nih.gov/28214452/
60. International Journal of Eating Disorders, Berry et al. 2024: https://onlinelibrary.wiley.com/doi/full/10.1002/eat.24192
61. BMC Public Health, Adams et al. 2017: https://link.springer.com/article/10.1186/s12889-017-4197-8
62. Dartmouth (Kotz group PDF): https://kotz.cs.dartmouth.edu/research/kramer-ally1/kramer-ally1.pdf
63. PEDro record: https://search.pedro.org.au/search-results/record-detail/50817
64. Adams MA, et al. Adaptive goal setting and financial incentives: a 2×2 factorial randomized controlled trial to increase adults' physical activity. *BMC Public Health* 2017;17:286 (same paper as [61]). PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC5372290/
65. PMC, Zhou et al. 2018: https://www.ncbi.nlm.nih.gov/pmc/articles/PMC5806006/
66. Same paper as [49] and [50]. DOI: https://doi.org/10.1093/jcr/ucac029
67. Lally P, van Jaarsveld CHM, Potts HWW, Wardle J. How are habits formed: modelling habit formation in the real world. *Eur J Soc Psychol* 2010;40(6):998–1009. DOI: https://doi.org/10.1002/ejsp.674
68. Levinson CA, Fewell L, Brosof LC. My Fitness Pal calorie tracker usage in the eating disorders. *Eat Behav* 2017;27:14–16. PubMed: https://pubmed.ncbi.nlm.nih.gov/28843591/
69. Kahawage P, Jumabhoy R, Hamill K, de Zambotti M, Drummond SPA. Validity, potential clinical utility, and comparison of consumer and research-grade activity trackers in Insomnia Disorder I: in-lab validation against polysomnography. *J Sleep Res* 2020;29(1):e12931. PubMed: https://pubmed.ncbi.nlm.nih.gov/31626361/
70. Latshang TD, Lo Cascio CM, Stöwhas AC, et al. Are nocturnal breathing, sleep, and cognitive performance impaired at moderate altitude (1,630–2,590 m)? *Sleep* 2013;36(12):1969–76. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC3825448/
71. Latshang TD, Mueller DJ, Lo Cascio CM, et al. Actigraphy of wrist and ankle for measuring sleep duration in altitude travelers. *High Alt Med Biol* 2016;17(3):194–202. DOI: https://doi.org/10.1089/ham.2016.0006
72. Nussbaumer-Ochsner Y, Schuepfer N, Siebenmann C, Maggiorini M, Bloch KE. High altitude sleep disturbances monitored by actigraphy and polysomnography. *High Alt Med Biol* 2011;12(3):229–36. DOI: https://doi.org/10.1089/ham.2010.1073
73. Bloch KE, Buenzli JC, Latshang TD, Ulrich S. Sleep at high altitude: guesses and facts. *J Appl Physiol* 2015;119(12):1466–80. DOI: https://doi.org/10.1152/japplphysiol.00448.2015
74. Stöwhas AC, Latshang TD, Lo Cascio CM, et al. Effects of acute exposure to moderate altitude on vascular function, metabolism and systemic inflammation. *PLoS One* 2013;8:e70081. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC3731354/
75. Bisang M, Latshang TD, Aeschbacher SS, et al. Nocturnal heart rate and cardiac repolarization in lowlanders with chronic obstructive pulmonary disease at high altitude: data from a randomized, placebo-controlled trial of nocturnal oxygen therapy. *Front Med* 2021;8:557369. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC7956979/
76. Siebenmann C, Rasmussen P, Hug M, et al. Parasympathetic withdrawal increases heart rate after 2 weeks at 3454 m altitude. *J Physiol* 2017;595:1619–26. DOI: https://doi.org/10.1113/JP273726
77. Cornwell WK 3rd, Baggish AL, Bhatta YKD, et al. Clinical implications for exercise at altitude among individuals with cardiovascular disease: a scientific statement from the American Heart Association. *J Am Heart Assoc* 2021;10:e023225. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC8649141/
78. Wehrlin JP, Hallén J. Linear decrease in VO2max and performance with increasing altitude in endurance athletes. *Eur J Appl Physiol* 2006;96(4):404–12. DOI: https://doi.org/10.1007/s00421-005-0081-9
79. Joyce KE, Ashdown K, Delamere JP, et al. Nocturnal pulse oximetry for the detection and prediction of acute mountain sickness: an observational study. *Exp Physiol* 2024;109(11):1856–68. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC11522851/
80. Boos CJ, Bye K, Sevier L, et al. High altitude affects nocturnal non-linear heart rate variability: PATCH-HA study. *Front Physiol* 2018;9:390. PMC: https://pmc.ncbi.nlm.nih.gov/articles/PMC5911497/
81. Mazzeo RS. Physiological responses to exercise at altitude: an update. *Sports Med* 2008;38(1):1–8. DOI: https://doi.org/10.2165/00007256-200838010-00001
82. Gines J, Hoag B, Mcarthur K, et al. The impact of trekking poles on smart-watch step counts during outdoor hiking in healthy adults. *Int J Exerc Sci Conf Proc* 2024;14(4):130 (conference abstract). Repository: https://digitalcommons.wku.edu/ijesab/vol14/iss4/130
