// SPDX-License-Identifier: GPL-3.0-only
// HUD layout and artwork by Jeonlegend97, from the Korean v1.1 patch assembled by SongGrylls.
// LocalizationPlus adapts the display inputs, translation and placement for current Veyra.
// Native Qt Quick 6 police dispatch subtitle & tactical status overlay for Veyra.
//
// Design contract:
//   * Pure presentation component: accepts only videoRect, caption, status,
//     currentTimeSec, and display options. No ASR, no demo controls, no private
//     Veyra C++ bridge dependencies.
//   * Strictly anchored to `videoRect` (actual displayed video frame inside the
//     player viewport), surviving window resize, fullscreen, and letterbox bars.
//   * Never grabs keyboard focus or intercepts pointer input. Marks visible
//     plates with `videoCover: true` and `passiveVideoCover: true` so Veyra's
//     native D3D12 video-cutout host renders them above the picture without
//     blocking video clicks or playback controls.
//   * Only `status` (confirmed dispatch facts) updates the status indicator;
//     provisional `caption` updates never alter status facts or cause horizontal
//     line jumping.

pragma ComponentBehavior: Bound
import QtQuick
import "HudLanguage.js" as HudLanguage
import QtQuick.Layouts

Item {
    id: root
    property string locale: "zh-Hans"
    property string labelLocale: ""
    property string uiLocale: "zh-Hans"
    // ViceWave: retain separate inks, adjustable backdrop and bounded placement.
    property color cardInkColor:"white"
    property color voiceInkColor:"white"
    property real cardBackground:0.6
    property real radioBackground:0.93
    property real cardAlpha:1
    property real radioAlpha:1
    property int editFocus:-1
    readonly property real focusX:(editFocus===2?captionBoxTop.x:policeStack.x)*hudScale
    readonly property real focusY:(editFocus===2?captionBoxTop.y:policeStack.y)*hudScale
    function message(key, fallback, params) {
        return (labelLocale && HudLanguage.base(labelLocale) !== "zh" && HudLanguage.text(labelLocale, key, params)) || fallback
    }
    FontLoader { id: arabicFont; source: "" }
    objectName: "policeOverlay"
    property real pixelRatio: Screen.devicePixelRatio

    // --- 1. Geometry anchored to actual video content rect -----------------
    // Callers pass the displayed video rect in this item's coordinate space
    // (excluding letterbox/pillarbox bars). Defaults to filling parent.
    property rect videoRect: Qt.rect(0, 0, width, height)
    property real topInset: 0       // Optional extra inset (e.g., pinned TopDock)
    property real bottomInset: 0    // Optional extra inset (e.g., transport bar)
    property bool reducedMotion: false

    // --- 2. Coexistence with Veyra GameSub & native GTA subtitles ----------
    // Matches Veyra's GameSubPosition: "belowOfficial" | "aboveOfficial" | "top" | "none"
    property string gameSubPosition: "belowOfficial"
    property bool gameSubActive: false

    // --- 3. Display preferences --------------------------------------------
    property bool showStatus: true
    property bool showCaption: true
    property string position: "topLeft" // Legacy common position
    property string statusPosition: position
    property string radioPosition: position
    property var statusPlacement: null
    property var radioPlacement: null
    readonly property bool bottomRight: !statusPlacement && statusPosition === "bottomRight"
    readonly property bool statusAlignRight: statusPlacement
        ? statusPlacement.rightSide : bottomRight
    readonly property bool statusMirrored: statusPlacement
        ? statusAlignRight && statusPlacement.lowerHalf : bottomRight
    readonly property bool radioAlignRight: radioPlacement ? radioPlacement.rightSide
        : radioPosition === "bottomRight" || radioPosition === "belowWanted"
    readonly property bool radioAnchoredBelow: radioPlacement ? radioPlacement.lowerHalf
        : radioPosition === "bottomRight" || radioPosition === "aboveMinimap" || relocateCaptionAboveNative
    readonly property bool radioMirrored: radioAlignRight && radioAnchoredBelow
    property bool showSourceText: false     // Optional English original, OFF by default
    property int radioSizePreset: 1        // Small / medium / large
    property real factExpireSec: 45         // Brightness threshold; backend facts remain intact
    property real statusIdleTimeoutSec: 30 // Entire detail card exits after no fact updates
    property real majorEventDurationSec: 6.5
    property real deploymentDurationSec: 20 // Minimum display lifetime; matching subtitles may extend it.
    property real deploymentCaptionTailSec: 5
    property var deploymentHoldUntil: ({})

    // A long subtitle for this exact audio may outlast the minimum display time.
    // Keep only active unit/timestamp keys; unrelated speech cannot renew them.
    function updateDeploymentHolds() {
        const next = {}, previous = deploymentHoldUntil
        const audioIds = (captionInputs || []).filter(c => c && c.visible !== false && c.provisional !== true)
            .map(c => String(c.audioId || "")).filter(id => id.length > 0)
        for (const item of (status && status.deployments || [])) {
            if (!item || item.updatedAt === undefined) continue
            const key = unitKey(item) + ":" + item.updatedAt
            let until = Math.max(Number(item.updatedAt) + deploymentDurationSec, Number(previous[key] || 0))
            if (audioIds.indexOf(item.assetId) >= 0)
                until = Math.max(until, currentTimeSec + deploymentCaptionTailSec)
            if (until >= currentTimeSec) next[key] = until
        }
        if (JSON.stringify(previous) !== JSON.stringify(next)) deploymentHoldUntil = next
    }
    property string snapshotKey: ""
    onStatusChanged: {
        snapshotKey = status ? JSON.stringify(status) : ""
        updateDeploymentHolds()
        syncCaptionClock()
        if (status && Object.keys(status).length) {
            refreshStatusPresentation()
            Qt.callLater(synchronizeSupport)
        } else synchronizeSupport()
    }
    onCaptionChanged: { updateDeploymentHolds(); syncCaptionClock() }
    onCaptionsChanged: updateDeploymentHolds()
    onCurrentTimeSecChanged: { updateDeploymentHolds(); refreshStatusPresentation() }

    // --- 4. Simulation / playback clock (seconds) --------------------------
    property real currentTimeSec: 0

    // --- 5. Fingerprint caption input (candidate or confirmed) -----------------
    // Shape:
    //   {
    //     visible: bool,
    //     provisional: bool,
    //     stableText: string,        // confirmed prefix (pinned at left)
    //     provisionalText: string,   // trailing tentative hypothesis
    //     text: string,              // full Chinese text (fallback)
    //     sourceText: string,        // optional English original
    //     speakerRole: string,       // dispatcher/officer; explicit recording metadata
    //     audioId: string,           // confirmed asset; extends its own support status
    //     updatedAt: real
    //   }
    property var caption: null
    // Optional concurrent records; null retains the original single-caption API.
    // Identity belongs to an utterance, never to its dispatcher/officer role.
    property var captions: null
    readonly property var captionInputs: captions !== null ? captions : caption ? [caption] : []
    // Keep a confirmed audio line in only one place when its support fact
    // is already shown in the notice or on the board.
    readonly property var boardAssetIds: deploymentItems.concat(supportNotice ? [supportNotice] : [])
        .map(item => item ? String(item.assetId || "") : "").filter(id => id.length > 0)
    readonly property var visibleCaptionInputs: {
        const seen = {}, values = []
        for (const value of captionInputs) {
            if (!captionIsVisible(value)) continue
            // A board entry must not consume the spoken line.
            const key = captionKey(value)
            if (seen[key]) continue
            seen[key] = true
            values.push(value)
        }
        // The worker sends newest first. Demo inputs can also supply a clock.
        if (values.every(v => typeof v.updatedAt === "number" && isFinite(v.updatedAt)))
            values.sort((a,b) => b.updatedAt-a.updatedAt)
        return values.slice(0,3)
    }

    // --- 6. Confirmed dispatch facts ONLY (independent timestamps) ---------
    // Shape:
    //   {
    //     visual:     { state, detail, updatedAt }, // visual/regained/lost/reported/suspected
    //     search:     { state, updatedAt }, // active/ordered/standdown
    //     appearances: [ { subjectId, name, identityConfirmed, description, marking, updatedAt } ],
    //     appearance: { description, marking, updatedAt }, // legacy unattributed single report
    //     threat:     { label, certainty, updatedAt },
    //     tracker:    { active, state, hasNewLocation, label, updatedAt },
    //     location:   { place, direction, heading, source, updatedAt }, // directions kept as metadata only
    //     mobility:   { mode, model, vehicleClass, description, colorKey, colorLabel,
    //                   modelUpdatedAt, vehicleClassUpdatedAt, colorKeyUpdatedAt,
    //                   updatedAt },
    //     suspects:   { state, label, identified, updatedAt }, // identified/multiple/split
    //     deployments: [ { unit, stage, label, assetId, updatedAt } ],
    //     majorEvent: { kind, label, updatedAt }
    //   }
    property var status: null
    // The input snapshot stays public and unchanged. Only the presentation
    // retains its previous facts while moving out of the picture.
    property var displayedStatus: null
    property string displayedStatusSignature: ""
    property real retainedStatusTime: 0
    readonly property real displayTimeSec: statusPresence.exiting ? retainedStatusTime : currentTimeSec
    property bool presentationReady: false
    onDisplayedStatusChanged: { prepareGeometry(); if (!statusWrapper.entryLayoutReady) Qt.callLater(arrangeStatusContent) }
    // A native HUD window may not have received a frame yet. Column positions
    // must be measured before the reveal, rather than waiting for render polish.
    function arrangeStatusContent() {
        function arrange(item) {
            for (const child of item.children) arrange(child)
            if (typeof item.forceLayout === "function") item.forceLayout()
        }
        arrange(statusContent)
    }
    onHasAnyStatusChanged: refreshStatusPresentation()
    function inputFact(value) {
        return value && value.updatedAt !== undefined && value.updatedAt !== null
            && !isNaN(value.updatedAt) && currentTimeSec >= Number(value.updatedAt)
    }
    function inputPeople(value) {
        if (!value) return []
        const people = (value.appearances || []).slice()
        if (people.length < 2 && value.appearance
            && !people.some(p => p.subjectId === value.appearance.subjectId)) people.push(value.appearance)
        return people
    }
    function latestStatusUpdate(value) {
        if (!value) return -1
        let latest = -1
        function include(fact) {
            if (!fact) return
            for (const key of Object.keys(fact)) {
                if (key !== "updatedAt" && !key.endsWith("UpdatedAt")) continue
                const stamp = fact[key]
                if (stamp !== undefined && stamp !== null && !isNaN(stamp)
                    && Number(stamp) >= 0 && Number(stamp) <= currentTimeSec)
                    latest = Math.max(latest,Number(stamp))
            }
        }
        for (const key of ["visual","search","wantedStyle","threat","mobility","displayLocation","location",
                           "knownLocation","deploymentLocation","action","intelligenceUpdate"])
            include(value[key])
        const people = inputPeople(value)
        for (const person of people) if (person.subjectId !== "suspect_c") include(person)
        for (const person of value.clothing || []) {
            if (person.subjectId === "suspect_c") continue
            for (const key of ["headgear","top","bottom","fullBody"]) include((person.parts || {})[key])
        }
        for (const item of value.deployments || []) if (visibleSupportUnit(item) && item.stage !== "reported") include(item)
        for (const item of value.deploymentPlans || []) if (visibleSupportUnit(item) && item.stage !== "reported") include(item)
        return latest
    }
    function inputStatusVisible(value) {
        if (!showStatus || !hasVideoArea || !value) return false
        if (value.recognition || value.trackingActive) return true
        const latest = latestStatusUpdate(value)
        if (latest < 0 || currentTimeSec-latest >= statusIdleTimeoutSec) return false
        if (inputFact(value.visual) && value.visual.state || inputFact(value.search) && value.search.state
            || inputFact(value.wantedStyle) || inputFact(value.threat) && value.threat.label
            || inputFact(value.mobility) && (value.mobility.description || value.mobility.mode)
            || locationForDisplay(value) !== null) return true
        const people = inputPeople(value)
        if (people.some(p => inputFact(p) && (p.description || p.marking || p.known === true
            || p.identityConfirmed === true))) return true
        if ((value.clothing || []).some(p => p.subjectId !== "suspect_c"
            && ["headgear","top","bottom","fullBody"].some(k => inputFact((p.parts || {})[k]) && p.parts[k].description))) return true
        return settledDeployments.some(item => availableDeploymentItems.some(current => unitKey(current) === unitKey(item)))
    }
    function refreshStatusPresentation() {
        if (!presentationReady) return
        if (!status || !Object.keys(status).length) {
            // An explicit state reset retires both panels immediately. A
            // nonempty snapshot that idles out still uses the normal exit.
            if (displayedStatus === null && !statusPresence.active && !statusPresence.shown
                && !majorPresence.active && !majorPresence.shown) return
            statusPresence.active = false
            majorPresence.active = false
            if (statusPresence.shown) statusPresence.dismiss()
            if (majorPresence.shown) majorPresence.dismiss()
            displayedStatus = null; retainedDeploymentItems = []
            factRevisions = ({}); textColors = ({})
            return
        }
        // Input handlers may run before dependent bindings have refreshed.
        const incoming = inputStatusVisible(status), event = showStatus ? supportNotice : null
        if (incoming) {
            retainedStatusTime = currentTimeSec
            const nextRetained = settledDeployments.filter(item => availableDeploymentItems.some(current => unitKey(current) === unitKey(item)))
            if (JSON.stringify(retainedDeploymentItems) !== JSON.stringify(nextRetained))
                retainedDeploymentItems = nextRetained
            const nextSig = snapshotKey
            if (displayedStatus === null || nextSig !== displayedStatusSignature) {
                displayedStatusSignature = nextSig
                displayedStatus = status
            }
        }
        else if (!status && !statusPresence.shown && displayedStatus !== null) {
            displayedStatusSignature = ""
            displayedStatus = null; factRevisions = ({}); textColors = ({})
        }
        statusPresence.active = incoming
        if (event) majorPresence.content = event
        majorPresence.active = event !== null
    }
    readonly property bool hasContent: statusPresence.shown || majorPresence.shown || supportTransitionActive
        || captionBoxTop.shown
    readonly property int sideEnterMs: 360
    readonly property int sideExitMs: 300
    // Keep the side safety edge fixed: dot -> vertical line -> panel.
    // Layout uses the full dimensions; only the visible frame unfolds.
    function revealHeight(fullHeight, progress) {
        const seed = Math.min(2,fullHeight)
        const t = Math.max(0,Math.min(1,(progress-0.14)/0.22))
        return seed+(fullHeight-seed)*(1-Math.pow(1-t,3))
    }
    function revealWidth(fullWidth, progress) {
        const seed = Math.min(2,fullWidth)
        const t = Math.max(0,Math.min(1,(progress-0.36)/0.64))
        const ease = t < 0.5 ? 4*t*t*t : 1-Math.pow(-2*t+2,3)/2
        return seed+(fullWidth-seed)*ease
    }

    // Non-interactive guarantee: never steal focus or block Veyra mouse events
    focus: false
    activeFocusOnTab: false
    enabled: false

    // Lay out once in 1080p game coordinates, then scale with the picture.
    // Window size never changes the displayed facts, typography or wrapping.
    readonly property real vW: Math.max(0, videoRect.width)
    readonly property real vH: Math.max(0, videoRect.height)
    readonly property real hudScale: Math.min(vW/1920, vH/1080)
    readonly property real designWidth: hudScale > 0 ? vW/hudScale : 1920
    readonly property real designHeight: hudScale > 0 ? vH/hudScale : 1080
    readonly property bool hasVideoArea: hudScale > 0
    readonly property string layoutMode: "proportional"
    readonly property bool chineseCard: cardLocale.startsWith("zh-")
    readonly property int pxHeadline: chineseCard ? 20 : 13
    readonly property int pxHeading: chineseCard ? 17 : 12
    readonly property int pxBody: chineseCard ? 18 : 12
    readonly property int pxSupport: chineseCard ? 13 : 12
    readonly property int pxMeta: chineseCard ? 15 : 11
    readonly property int pxAge: pxMeta
    readonly property int headlineWeight: chineseCard ? Font.DemiBold : Font.Bold
    readonly property int badgeWeight: Font.DemiBold
    readonly property int bodyWeight: Font.Medium
    readonly property int headingWeight: chineseCard ? Font.DemiBold : Font.Normal
    readonly property int speakerWeight: Font.Medium
    readonly property int radioSizeIndex: radioPlacement ? 0 : Math.max(0, Math.min(2, radioSizePreset))
    readonly property int pxCaption: [18,24,28][radioSizeIndex]
    readonly property int pxSource: [14,19,22][radioSizeIndex]
    // Qt font.pixelSize is integral. Scale glyphs (not icons or panel margins)
    // by the fractional design delta: 1 px on the card and 2 px on radio at 1440p.
    function cardTextScale(px) { return chineseCard && px > 0 ? 1 - 0.75/px : 1 }
    function radioTextScale(px) { return px > 0 ? 1 - 1.5/px : 1 }
    readonly property int clueIconSize: 16
    readonly property int clueGap: 6
    readonly property int supportChipHeight: 26
    readonly property int radioIconSize: 20
    readonly property int radioRowGap: 8
    function iconUrl(name) { return Qt.resolvedUrl("icons/" + name + ".svg") }
    // Shared grid: label, optional glyph, value and a right-aligned age column.
    readonly property int labelColumnWidth: Math.max(60, Math.ceil(Math.max(metaMetrics.advanceWidth((root.uiLocale==="zh-Hant"?"警力部署點":qsTr("警力部署点"))), metaMetrics.advanceWidth(qsTr("已知位置")), metaMetrics.advanceWidth((root.uiLocale==="zh-Hant"?"載具":qsTr("载具"))))) + 4)
    readonly property int glyphColumnWidth: 14
    readonly property int factGap: 7
    readonly property real chipHeight: Math.ceil(metaMetrics.height) + 6
    readonly property real smallBadgeHeight: Math.ceil(smallMetaMetrics.height) + 4
    // Reserve the full seconds/minutes range before the first clock tick.
    readonly property real ageColumnWidth: Math.ceil(ageMetrics.advanceWidth((root.uiLocale==="zh-Hant"?"%1分鐘前":qsTr("%1分钟前")).arg(999)))
    readonly property real chipAgeColumnWidth: Math.ceil(Math.max(ageMetrics.advanceWidth(qsTr("%1秒前").arg(59)), ageMetrics.advanceWidth((root.uiLocale==="zh-Hant"?"%1分鐘前":qsTr("%1分钟前")).arg(1))))
    CardMetrics { id: metaMetrics; font.pixelSize: root.pxMeta }
    CardMetrics { id: supportMetrics; font.pixelSize: root.pxMeta }
    CardMetrics { id: depMetrics; font.pixelSize: root.pxSupport }
    CardMetrics { id: headingMetrics; font.pixelSize: root.pxHeading; typeWeight: root.headingWeight }
    CardMetrics { id: smallMetaMetrics; font.pixelSize: root.pxMeta }
    CardMetrics { id: ageMetrics; font.pixelSize: root.pxMeta }

    FontLoader { id: policeCaptionChineseFont; source: "fonts/SourceHanSansSC-Regular.otf" }
    FontLoader { id: policeEnglishFont; source: "fonts/RobotoCondensed-Medium.ttf" }
    FontLoader { id: policeCardChineseFont; source: "fonts/SourceHanSansSC-Medium.otf" }
    FontLoader { id: spoqaRegular; source: "" }
    FontLoader { id: spoqaMedium; source: "" }
    FontLoader { id: spoqaBold; source: "" }
    FontLoader { id: suitRegular; source: "" }
    FontLoader { id: suitMedium; source: "" }
    FontLoader { id: suitBold; source: "" }
    readonly property bool suitReady: suitMedium.status === FontLoader.Ready
    readonly property string labelFont: chineseCard ? cardCjkFamily
        : suitReady && HudLanguage.base(uiLocale || labelLocale || Qt.uiLanguage) === "ko"
        ? suitMedium.name : uiFont
    readonly property bool spoqaReady: spoqaMedium.status === FontLoader.Ready
    readonly property string uiFont: spoqaReady ? spoqaMedium.name
        : Qt.platform.os === "windows" ? "Malgun Gothic"
        : Qt.platform.os === "osx" ? "Apple SD Gothic Neo" : "Noto Sans CJK KR"
    // Keep the original-language line lighter unless it is itself Chinese.
    function chineseCaption(text) { return HudLanguage.isChineseCaption(text, locale) }
    function sourceCaptionWeight(text) { return chineseCaption(text) ? Font.Medium : Font.Normal }
    function primaryCaptionInk(text) { return root.voiceInkColor }
    readonly property color cSubtitleText: "#F5F5F5"
    // [dx, dy, opacity] taps; the UI runs on the software scenegraph, where
    // MultiEffect cannot draw, so the 3px blur is built from offset copies.
    readonly property var subtitleShadowTaps: {
        const taps = []
        for (let i = 0; i < 8; ++i) {
            const a = i*Math.PI/4
            taps.push([1.5*Math.cos(a), 1.5*Math.sin(a), 0.27])
            taps.push([3*Math.cos(a+Math.PI/8), 3*Math.sin(a+Math.PI/8), 0.08])
        }
        return taps
    }
    // Qt on Windows can report the broader Roboto family for the same file.
    // Select the condensed family explicitly after the Medium face is loaded.
    readonly property string englishFont: spoqaReady ? spoqaMedium.name
        : policeEnglishFont.status === FontLoader.Ready ? "Roboto Condensed" : "sans-serif"
    function captionFont(text) {
        if (suitReady && HudLanguage.hasHangul(text)) return suitMedium.name
        if (chineseCaption(text) && policeCaptionChineseFont.status === FontLoader.Ready)
            return policeCaptionChineseFont.name
        if (HudLanguage.isRtl(locale)) return HudLanguage.captionFamily(locale, arabicFont.name)
        return /[\u1100-\u11ff\u3130-\u318f\ua960-\ua97f\uac00-\ud7ff\u3400-\u9fff\uf900-\ufaff\u{20000}-\u{323af}]/u.test(text) ? uiFont : englishFont
    }
    onLabelFontChanged: Qt.callLater(arrangeStatusContent)

    // The bundled TrueType collection registers all regional families.
    // Select a face explicitly so Chinese labels do not inherit Korean or JP glyphs.
    FontLoader { id: cardEastAsian; source: "" }
    FontLoader { id: cardLatin; source: "" }
    readonly property string cardLocale: HudLanguage.cardFontLocale(uiLocale || labelLocale || Qt.uiLanguage)
    readonly property string cardCjkFamily: cardEastAsian.status !== FontLoader.Ready
        || (cardLocale === "zh-Hans" && policeCaptionChineseFont.status === FontLoader.Ready)
        ? policeCaptionChineseFont.name
        : cardLocale === "zh-Hant" ? "Source Han Sans TC VF"
        : cardLocale === "zh-HK" ? "Source Han Sans HC VF"
        : cardLocale === "ja" ? "Source Han Sans VF"
        : "Source Han Sans SC VF"
    function cardFont(text, weight) {
        const value = String(text || "")
        if (suitReady && (HudLanguage.hasHangul(value) || cardLocale === "ko" && !HudLanguage.hasHan(value)))
            return suitMedium.name
        if (cardEastAsian.status === FontLoader.Ready && HudLanguage.hasKana(value))
            return "Source Han Sans VF"
        // The bundled static SC faces stop at Medium. Use the real 600 axis
        // for headings, including their width and baseline measurements.
        if (cardLocale === "zh-Hans" && weight > Font.Medium && cardEastAsian.status === FontLoader.Ready)
            return "Source Han Sans SC VF"
        if (HudLanguage.hasHan(value) || cardLocale.startsWith("zh-") || cardLocale === "ja")
            return cardCjkFamily
        if (HudLanguage.isRtl(cardLocale) && arabicFont.status === FontLoader.Ready)
            return arabicFont.name
        return cardLatin.status === FontLoader.Ready ? cardLatin.name : cardCjkFamily
    }
    function cardWeight(family, weight) {
        return family.startsWith("Source Han Sans") && family.endsWith(" VF")
            || family === cardLatin.name || family === arabicFont.name ? {wght: weight} : {}
    }
    onCardCjkFamilyChanged: Qt.callLater(arrangeStatusContent)
    onCardLocaleChanged: Qt.callLater(arrangeStatusContent)

    component CardText: HudText {
        scale: root.cardTextScale(font.pixelSize)
        transformOrigin: horizontalAlignment === Text.AlignRight ? Item.Right
            : horizontalAlignment === Text.AlignHCenter ? Item.Center : Item.Left
        property int typeWeight: root.chineseCard ? Font.Medium : Font.Normal
        readonly property string typeFamily: root.cardFont(text, typeWeight)
        font.family: typeFamily
        font.weight: typeWeight
        font.variableAxes: root.cardWeight(typeFamily, typeWeight)
    }
    // Rows sit on the icon centreline. Align the painted text, not the
    // font box, which reserves different space above and below the glyphs.
    component CardRowText: CardText {
        id: rowText
        TextMetrics { id: rowMetrics; font: rowText.font; text: rowText.text }
        readonly property rect inkBounds: rowMetrics.tightBoundingRect
        transform: Translate {
            y: rowText.text.length
                ? (rowText.height - rowText.inkBounds.height) / 2 - rowText.baselineOffset - rowText.inkBounds.y
                : 0
        }
    }
    component CardTicker: DispatchTicker {
        textScale: root.cardTextScale(font.pixelSize)
        property int typeWeight: Font.Medium
        readonly property string typeFamily: root.cardFont(text, typeWeight)
        font.family: typeFamily
        font.weight: typeWeight
        font.variableAxes: root.cardWeight(typeFamily, typeWeight)
    }
    component CardMetrics: FontMetrics {
        property string sample: ""
        property int typeWeight: root.chineseCard ? Font.Medium : Font.Normal
        readonly property string typeFamily: root.cardFont(sample, typeWeight)
        font.family: typeFamily
        font.weight: typeWeight
        font.variableAxes: root.cardWeight(typeFamily, typeWeight)
    }

    component HudText: Text {
        font.family: root.labelFont
        font.weight: Font.Medium
        // PF5: reuse distance-field glyphs during animated layout changes.
        renderType: Text.QtRendering
        antialiasing: true
        font.hintingPreference: root.chineseCard ? Font.PreferNoHinting : Font.PreferDefaultHinting
    }

    // At small sizes Windows software rendering snaps strokes to the pixel
    // grid. Render just the occupied panels at 2x and filter back to the
    // original bounds. Cap at 4x design size for high DPI and custom zoom.
    function panelTexture(w, h, placement) {
        const factor = Math.min(4, 2*hudScale*pixelRatio*(placement?.scale ?? 1))
        return Qt.size(Math.max(1, Math.ceil(w*factor)), Math.max(1, Math.ceil(h*factor)))
    }
    // Qt 6.8's software layer shifts and crops the panel vertically on
    // scaled Windows displays. Draw into the window at its native DPI there.
    readonly property bool smoothChinese: Qt.platform.os === "windows" && chineseCard
        && Screen.devicePixelRatio === 1 && pixelRatio === 1

    // v1.1 Clue Icon (icons/*.svg, 16px). Rasterized at the final video-scaled
    // size so 1440p/4K stay crisp.
    component ClueIcon: Image {
        property string name: ""
        readonly property bool assetReady: status === Image.Ready
        readonly property int rasterPx: Math.ceil(width*Math.max(1,root.hudScale)*Math.max(1,root.pixelRatio))
        width: root.clueIconSize
        height: root.clueIconSize
        source: name ? root.iconUrl(name) : ""
        sourceSize: Qt.size(rasterPx, rasterPx)
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: true
    }

    // Keep layout on the 1080p design grid, but paint each glyph and the
    // panel outline at its displayed size. Canvas applies the window DPR.
    component HudCanvas: Item {
        id: artwork
        signal paint(var painter)
        readonly property real rasterScale: Math.max(1,root.hudScale)
        readonly property real pixelRatio: root.pixelRatio
        function requestPaint() { raster.requestPaint() }
        Canvas {
            id: raster
            objectName: "policeHudRaster"
            width: Math.ceil(artwork.width*artwork.rasterScale)
            height: Math.ceil(artwork.height*artwork.rasterScale)
            antialiasing: artwork.antialiasing
            transform: Scale {
                xScale: raster.width > 0 ? artwork.width/raster.width : 1
                yScale: raster.height > 0 ? artwork.height/raster.height : 1
            }
            onPaint: {
                if (artwork.width<=0 || artwork.height<=0) return
                const ctx=getContext("2d")
                ctx.reset()
                ctx.clearRect(0,0,width,height)
                ctx.scale(width/artwork.width,height/artwork.height)
                artwork.paint(ctx)
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onRasterScaleChanged: requestPaint()
        onPixelRatioChanged: requestPaint()
    }

    function dur(ms) { return reducedMotion ? 0 : ms }
    readonly property int radiusPanel: 2
    readonly property int statusCornerRadius: 16
    readonly property int captionCornerRadius: 16
    readonly property int statusOutlineWidth: 2
    readonly property int radiusBadge: 1
    readonly property int animEnterMs: 150
    readonly property int animExitMs: 200
    readonly property int layoutDurationMs: 240
    // Existing 1080p gameplay frames place the minimap between x=32 and x=332.
    readonly property real nativeMinimapWidth: 362
    readonly property int statusHorizontalPadding: 14
    property real statusMinWidth: 260
    property real statusMaxWidth: nativeMinimapWidth
    readonly property real captionMinWidth: 0
    property real captionMaxWidth: 620
    property real statusMaxHeight: 520
    // Align with the native minimap's left edge in the 1080p game canvas.
    readonly property real hudLeftMargin: 32
    // Reserve the native health/stamina/focus stack even when its bars are hidden.
    readonly property real hudTopMargin: 140
    // Leave the lower-right native interaction prompts a clear bottom band.
    readonly property real hudBottomMargin: 132
    readonly property real detachedCardBottomMargin: 76
    // The native minimap begins about 196 design pixels above the bottom.
    readonly property real aboveMinimapMargin: 212
    // Leaves room for the stars, indicators and optional ammunition readout.
    readonly property real belowWantedOffset: 204
    readonly property real statusWidthLimit: Math.max(0, Math.min(nativeMinimapWidth,statusMaxWidth, designWidth-2*hudLeftMargin))
    readonly property real captionWidthLimit: Math.max(0, Math.min(captionMaxWidth, designWidth-2*hudLeftMargin))
    readonly property real statusHeightLimit: statusPlacement
        ? Math.min(statusMaxHeight, 1080/statusPlacement.scale-48)
        : Math.max(0, Math.min(statusMaxHeight,
        designHeight*0.74-hudTopMargin-(hudScale > 0 ? topInset/hudScale : 0)))
    CardMetrics { id: headlineMetrics; font.pixelSize: root.pxHeadline; sample: root.headerTitle; typeWeight: root.headlineWeight }
    CardMetrics { id: badgeMetrics; font.pixelSize: root.pxAge; sample: root.statusBadgeText(); typeWeight: root.badgeWeight }
    function chipMeasure(label) { return metaMetrics.advanceWidth(label) + chipAgeColumnWidth + 38 }
    // These are upper bounds. Short reports use a compact card; long values
    // scroll inside the bounded column instead of extending into the picture.
    readonly property int recognitionMask: status ? Number(status.recognition || 0) : 0
    readonly property bool vehicleKnown: !!(recognitionMask & 4)
    readonly property int intelBits: recognitionMask
    readonly property string lawLabel: intelBits ? "外貌 · 衣着 · 载具" : ""
    component SignalGlyph: Image {
        property int kind: 0
        property bool known:false
        readonly property var paths:[
            "M8 4a4 4 0 1 0 8 0a4 4 0 1 0 -8 0 M2 21Q2 11 12 11T22 21Z",
            "M8 3L1 7L4 12L7 10V22H17V10L20 12L23 7L16 3Q12 9 8 3Z",
            "M3 10L6 4H18L21 10L23 12V20H19V17H5V20H1V12Z M3 10H21 M4 14H7 M17 14H20",
            "M12 22Q3 13 4 9A8 8 0 1 1 20 9Q21 13 12 22Z M9 9A3 3 0 1 0 15 9A3 3 0 1 0 9 9",
            "M1 16V12L5 11L9 6H15L19 11L23 12V16H20 M14 16H9 M3 16A3 3 0 1 0 9 16A3 3 0 1 0 3 16 M14 16A3 3 0 1 0 20 16A3 3 0 1 0 14 16",
            "M12 2L22 6Q22 18 12 22Q2 18 2 6Z",
            "M12 1L15 8L23 9L17 14L19 22L12 18L5 22L7 14L1 9L9 8Z",
            "M2 3H22 M12 3V7 M1 8L4 13H8 M8 8H16Q22 8 22 15H8Z M11 16V19 M18 16V19 M6 19H22",
            "M2 6H22V14H2Z M6 14L3 21 M18 14L21 21 M3 13L9 6 M11 14L18 6"]
        sourceSize:Qt.size(64,64)
        source:"data:image/svg+xml,"+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="-1 -1 26 26"><path d="'+paths[kind]+'" fill="none" stroke="'+(kind>=5?["#69bcff","#79eb9d","#ffb858","#ffdb40"][kind-5]:known?"#ff6667":"#99999e")+'" stroke-width="1.65" stroke-linejoin="round"/></svg>')
    }
    component BText: Text {
        font.family: root.labelFont
        font.pixelSize: 15
        font.weight: Font.DemiBold
        color: root.cardInkColor
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }
    readonly property real desiredStatusWidth: statusWidthLimit


    // One frame clock for all geometry. Keep fractional positions through
    // intermediate frames so scaled HUDs do not jump between whole pixels.
    // Retargeting preserves velocity; idle HUDs do not run a frame callback.
    property var motionScalars: []
    property bool geometryHolding: false
    property var previousStructure: []
    readonly property bool layoutAnimating: motionClock.running
    function structureKeys(value) {
        if (!value) return []
        const keys = ["visual", "search", "mobility", "location", "threat", "majorEvent"]
            .filter(key => !!value[key])
        for (const p of (value.clothing || [])) {
            keys.push("person:" + p.subjectId)
            for (const part of Object.keys(p.parts || {})) keys.push("clothing:"+p.subjectId+":"+part)
        }
        for (const p of (value.appearances || [])) keys.push("person:" + p.subjectId)
        for (const d of (value.deployments || [])) keys.push("unit:" + d.unit)
        return keys
    }
    function prepareGeometry() {
        const next = structureKeys(displayedStatus)
        const removed = previousStructure.some(key => next.indexOf(key) < 0)
        const added = next.some(key => previousStructure.indexOf(key) < 0)
        previousStructure = next
        if (removed && !reducedMotion) holdGeometry()
        else if (added || reducedMotion) { contractionDelay.stop(); geometryHolding = false }
    }
    function holdGeometry() {
        if (reducedMotion) return
        geometryHolding = true
        contractionDelay.restart()
    }
    Timer {
        id: contractionDelay; interval: 50
        onTriggered: { root.geometryHolding = false; motionClock.running = true }
    }
    FrameAnimation {
        id: motionClock
        running: false
        onTriggered: {
            let moving = false
            const dt = Math.min(frameTime, 0.05)
            for (const scalar of root.motionScalars) moving = scalar.step(dt) || moving
            running = moving
        }
    }
    component DampedScalar: QtObject {
        id: scalar
        property real target: 0
        property real value: 0
        property real velocity: 0
        property real omega: 28
        property bool ready: false
        property bool frozen: false
        property bool settleHidden: false
        property bool deferred: root.geometryHolding
        readonly property bool animating: !frozen && (Math.abs(target-value) > 0.01 || Math.abs(velocity) > 0.1)
        function snap() { value = target; velocity = 0 }
        function wake() {
            if (!ready) return
            if (root.reducedMotion || settleHidden) snap()
            else motionClock.running = true
        }
        function step(dt) {
            if (frozen || !ready) return false
            if (root.reducedMotion) { snap(); return false }
            if (!animating) return false
            if (deferred) return true
            const diff = value-target, c = velocity+omega*diff, decay = Math.exp(-omega*dt)
            value = target+(diff+c*dt)*decay
            velocity = (velocity-omega*c*dt)*decay
            if (Math.abs(value-target) < 0.01 && Math.abs(velocity) < 0.1) snap()
            return animating
        }
        onTargetChanged: wake()
        onFrozenChanged: wake()
        onSettleHiddenChanged: wake()
        onDeferredChanged: wake()
        Component.onCompleted: { snap(); ready = true; root.motionScalars = root.motionScalars.concat([scalar]) }
        Component.onDestruction: root.motionScalars = root.motionScalars.filter(item => item !== scalar)
        property Connections accessibility: Connections {
            target: root
            function onReducedMotionChanged() { scalar.wake() }
        }
    }
    // Reverse row positions, not glyphs. Positioners retain their normal size
    // calculations and each moving fact keeps its own existing animator.
    component MirrorStatusRow: Translate {
        required property Item item
        y: root.statusMirrored && item.parent ? item.parent.height - 2*item.y - item.height : 0
    }
    component LayoutShift: Translate {
        id: layoutShift
        required property Item item
        property real lift: 0
        property bool frozen: false
        property bool mirrorVertical: false
        property DampedScalar position: DampedScalar {
            target: layoutShift.item.y; frozen: layoutShift.frozen
            settleHidden: !layoutShift.frozen && layoutShift.item.opacity < 0.01
        }
        property DampedScalar horizontal: DampedScalar { target: layoutShift.item.x; frozen: layoutShift.frozen }
        x: horizontal.value-item.x
        y: (mirrorVertical ? -1 : 1)*(position.value-item.y+lift)
    }
    component SidePresence: QtObject {
        id: side
        property bool active: false
        property bool shown: false
        property bool ready: false
        property real progress: 0
        property var content: null
        property bool revealReady: true
        property bool preparing: false
        readonly property bool entering: shown && active && progress < 1
        readonly property bool exiting: shown && !active
        signal preparingEntry()
        signal retired()
        function enterWhenReady() {
            if (!ready || !active || !shown || !revealReady || preparing || root.reducedMotion || motion.running) return
            motion.to = 1; motion.duration = Math.round(root.sideEnterMs*(1-progress))
            motion.easing.type = Easing.Linear; motion.start()
        }
        function refresh() {
            if (!ready) return
            motion.stop()
            if (root.reducedMotion) {
                progress = active ? 1 : 0; shown = active
                if (!active) { content = null; retired() }
            } else if (active) {
                if (!shown) {
                    preparing = true; shown = true; progress = 0
                    preparingEntry(); preparing = false
                }
                enterWhenReady()
            } else if (shown) {
                motion.to = 0; motion.duration = Math.round(root.sideExitMs*progress)
                motion.easing.type = Easing.Linear; motion.start()
            } else { content = null; retired() }
        }
        function dismiss() {
            motion.stop()
            progress = 0; shown = false; content = null
            retired()
        }
        property Timer refreshLater: Timer { interval:0; onTriggered:side.refresh() }
        property NumberAnimation motion: NumberAnimation {
            target: side; property: "progress"
            onFinished: if (!side.active) { side.shown = false; side.content = null; side.retired() }
        }
        onActiveChanged: side.refreshLater.restart()
        onRevealReadyChanged: enterWhenReady()
        Component.onCompleted: { ready = true; refresh() }
        property Connections accessibility: Connections {
            target: root
            function onReducedMotionChanged() { side.refresh() }
        }
    }

    // Presentation-only retention: facts remain unchanged in the public status
    // snapshot. An exiting view keeps its last content for exactly its fade.
    component FactPresence: QtObject {
        id: presence
        property var source: null
        property var content: null
        readonly property bool active: !!source
        property bool shown: false
        property bool ready: false
        property bool wasActive: false
        property real level: 0
        property real lift: 0
        property int enterDelay: 35
        property bool revealReady: true
        property bool delayElapsed: false
        function revealWhenReady() {
            if (!active || !delayElapsed || !revealReady) return
            fade.to = 1; fade.duration = 140; fade.easing.type = Easing.OutCubic; fade.start()
            shift.to = 0; shift.duration = 140; shift.start()
            delayElapsed = false
        }
        function refresh() {
            if (!ready) return
            if (active) content = source
            if (active === wasActive) return
            wasActive = active
            entrance.stop(); fade.stop(); shift.stop()
            if (root.reducedMotion) {
                shown = active; level = active ? 1 : 0; lift = 0
                if (!active) content = null
                return
            }
            if (active) {
                if (!shown) { level = 0; lift = 4 }
                shown = true
                delayElapsed = false
                entrance.start()
            } else {
                fade.to = 0; fade.duration = 90; fade.easing.type = Easing.OutQuad; fade.start()
                shift.to = -2; shift.duration = 90; shift.start()
            }
        }
        property Timer entrance: Timer {
            interval: presence.enterDelay
            onTriggered: { presence.delayElapsed = true; presence.revealWhenReady() }
        }
        property NumberAnimation fade: NumberAnimation {
            target: presence; property: "level"
            onFinished: if (!presence.active) { presence.shown = false; presence.content = null }
        }
        property NumberAnimation shift: NumberAnimation {
            target: presence; property: "lift"; easing.type: Easing.OutCubic
        }
        onSourceChanged: refresh()
        onActiveChanged: refresh()
        onRevealReadyChanged: revealWhenReady()
        Component.onCompleted: { ready = true; refresh() }
        property Connections accessibility: Connections {
            target: root
            function onReducedMotionChanged() {
                if (!root.reducedMotion) return
                entrance.stop(); fade.stop(); shift.stop()
                presence.shown = presence.active; presence.level = presence.active ? 1 : 0; presence.lift = 0
                if (!presence.active) presence.content = null
            }
        }
    }
    component MotionBlock: Item {
        id: block
        default property alias contents: plane.data
        property alias source: presence.source
        readonly property var presented: presence.content
        readonly property bool active: presence.active
        property real bottomPadding: 0
        readonly property real naturalHeight: Math.ceil(plane.childrenRect.y+plane.childrenRect.height+bottomPadding)
        implicitHeight: active ? naturalHeight : 0
        height: implicitHeight
        visible: presence.shown
        opacity: presence.level
        transform: [
            MirrorStatusRow { item: block },
            LayoutShift { item: block; frozen: !block.active; lift: presence.lift; mirrorVertical: root.statusMirrored }
        ]
        FactPresence {
            id: presence
            // Fade in as the leading line clears the edge. statusCard clips the rest.
            readonly property real lead: Math.min(12,block.naturalHeight)
            revealReady: block.naturalHeight > 0 && (root.statusMirrored
                ? block.topInCard + block.naturalHeight >= lead
                : statusCard.height - block.topInCard >= lead)
        }
        readonly property real topInCard: {
            const geometryDependency = statusCard.height+statusContent.height+statusBody.height+y+naturalHeight
                + (root.statusMirrored ? 1 : 0)
            return mapToItem(statusCard,0,0).y
        }
        Item { id: plane; width: block.width; height: childrenRect.height }
    }

    // Repeater delegates can be recreated by an unrelated snapshot. Remember
    // each displayed fact's revision so only the changed fact animates.
    property var factRevisions: ({})
    component FactMotion: QtObject {
        id: cue
        objectName: "policeFactMotion"
        required property string factKey
        property string revision: ""
        property bool available: true
        property bool ready: false
        property real level: 1
        property real lift: 0
        property real highlight: 0
        readonly property bool motionAllowed: !root.reducedMotion
        property ParallelAnimation reveal: ParallelAnimation {
            NumberAnimation { target: cue; property: "level"; to: 1; duration: root.dur(120); easing.type: Easing.OutCubic }
            NumberAnimation { target: cue; property: "lift"; to: 0; duration: root.dur(120); easing.type: Easing.OutCubic }
            NumberAnimation { target: cue; property: "highlight"; to: 0; duration: root.dur(700); easing.type: Easing.OutCubic }
        }
        function refresh() {
            if (!ready || !available || !revision) return
            const changed = root.factRevisions[factKey] !== revision
            root.factRevisions[factKey] = revision
            if (changed && motionAllowed) {
                reveal.stop(); level = Math.min(level,0.45); lift = 2
                highlight = Math.max(highlight,0.13); reveal.start()
            }
        }
        onRevisionChanged: refresh()
        onAvailableChanged: refresh()
        onMotionAllowedChanged: {
            if (!motionAllowed) { reveal.stop(); level = 1; lift = 0; highlight = 0 }
        }
        Component.onCompleted: { ready = true; refresh() }
    }
    component ToneTransition: QtObject {
        id: tone
        required property color targetColor
        property color value: "transparent"
        property bool ready: false
        readonly property bool motionAllowed: !root.reducedMotion
        property int durationMs: 250
        property ColorAnimation shift: ColorAnimation {
            target: tone; property: "value"
            duration: root.dur(tone.durationMs)
        }
        function refresh() {
            if (!ready) return
            shift.stop()
            if (!motionAllowed) value = targetColor
            else { shift.to = targetColor; shift.restart() }
        }
        onTargetColorChanged: refresh()
        onMotionAllowedChanged: refresh()
        Component.onCompleted: { ready = true; value = targetColor }
    }
    property var textColors: ({})
    component FactText: CardText {
        typeWeight: root.bodyWeight
        id: inkText
        required property string inkKey
        property color targetInk: root.cInkPrimary
        property bool ready: false
        property color shade: "#C4C4C4"
        property int fadeMs: root.animEnterMs
        color: shade
        function refresh() {
            if (!ready) return
            const next = targetInk.toString()
            let record = root.textColors[inkKey]
            if (!record || record.target !== next) {
                record = {shade: record ? record.shade : next, target: next, until: Date.now()+root.dur(root.animEnterMs)}
                root.textColors[inkKey] = record
            }
            fadeMs = Math.max(0, record.until-Date.now())
            inkFade.stop()
            if (root.reducedMotion || fadeMs === 0) shade = targetInk
            else { inkFade.to = targetInk; inkFade.restart() }
        }
        ColorAnimation { id: inkFade; target: inkText; property: "shade"; duration: root.dur(inkText.fadeMs) }
        onShadeChanged: { if (ready && root.textColors[inkKey]) root.textColors[inkKey].shade = shade.toString() }
        onTargetInkChanged: refresh()
        Component.onCompleted: {
            shade = root.textColors[inkKey] ? root.textColors[inkKey].shade : targetInk
            ready = true; refresh()
        }
        Connections {
            target: root
            function onReducedMotionChanged() { if (root.reducedMotion) { inkFade.stop(); inkText.shade = inkText.targetInk } }
        }
    }

    // One clipped line shared by radio captions and long place names. Length
    // never affects panel geometry. Reduced motion uses static text slices.
    component DispatchTicker: Item {
        id: ticker
        property string text: ""
        property string richText: ""
        property string textObjectName: ""
        property string resetKey: ""
        property font font
        property color color: root.cInkPrimary
        property bool running: true
        property bool layoutSettled: !root.layoutAnimating
        property real pixelsPerSecond: 42
        property int startPauseMs: 1200
        property int endPauseMs: 1800
        property real offset: 0
        property bool centerShortText: true
        property bool alignShortRight: false
        property int pageIndex: 0
        property bool ready: false
        property real textScale: 1
        property real xStretch: 1
        property var shadowTaps: []
        readonly property string singleLine: text.replace(/[\r\n]+/g, " ")
        // A locale switch can change the font while the place name stays
        // identical. Bind both ink bounds and width to the new font.
        TextMetrics { id: lineMetrics; font: ticker.font; text: ticker.singleLine }
        readonly property real overflow: Math.max(0, implicitWidth-width)
        readonly property bool motionAllowed: !root.reducedMotion
        readonly property var pages: {
            // Scrolling never needs pagination. Avoid measuring every prefix
            // again on each intermediate width during a live resize.
            if (motionAllowed || overflow <= 0) return [singleLine]
            const out = [], chars = Array.from(singleLine)
            let line = ""
            for (const ch of chars) {
                if (line && metrics.advanceWidth(line+ch)*xStretch*textScale > Math.max(1,width)) { out.push(line); line = "" }
                line += ch
            }
            if (line || !out.length) out.push(line)
            return out
        }
        FontMetrics { id: metrics; font: ticker.font }
        implicitWidth: Math.ceil(lineMetrics.advanceWidth*xStretch*textScale)
        implicitHeight: Math.ceil(metrics.height*textScale)
        height: implicitHeight
        baselineOffset: tickerText.y + tickerText.baselineOffset*textScale
        clip: true
        Accessible.name: text
        function restart() {
            if (!ready) return
            scroll.stop(); offset = 0; pageIndex = 0
            if (running && visible && motionAllowed && layoutSettled && overflow > 0) scroll.start()
        }
        onTextChanged: Qt.callLater(restart)
        onResetKeyChanged: Qt.callLater(restart)
        onOverflowChanged: Qt.callLater(restart)
        onMotionAllowedChanged: restart()
        onRunningChanged: { if (running) restart(); else scroll.stop() }
        onLayoutSettledChanged: restart()
        onVisibleChanged: restart()
        Component.onCompleted: { ready = true; Qt.callLater(restart) }
        SequentialAnimation {
            id: scroll
            loops: Animation.Infinite
            PauseAnimation { duration: ticker.startPauseMs }
            NumberAnimation { target: ticker; property: "offset"; from: 0; to: ticker.overflow; duration: Math.max(1,Math.ceil(ticker.overflow/ticker.pixelsPerSecond*1000)); easing.type: Easing.Linear }
            PauseAnimation { duration: ticker.endPauseMs }
            PropertyAction { target: ticker; property: "offset"; value: 0 }
        }
        Timer {
            running: ticker.ready && ticker.running && ticker.visible && !ticker.motionAllowed && ticker.pages.length > 1
            repeat: true
            interval: Math.max(2000,ticker.pages[Math.min(ticker.pageIndex,ticker.pages.length-1)].length*200+800)
            onTriggered: ticker.pageIndex = (ticker.pageIndex+1)%ticker.pages.length
        }
        Repeater {
            model: ticker.shadowTaps
            delegate: HudText {
                required property var modelData
                scale: ticker.textScale
                transformOrigin: Item.TopLeft
                x: tickerText.x + modelData[0]
                y: tickerText.y + modelData[1]
                opacity: modelData[2]
                text: tickerText.text.replace(/<\/?font[^>]*>/gi, "")
                textFormat: Text.StyledText
                font: ticker.font
                color: "#000000"
                wrapMode: Text.NoWrap
            }
        }
        HudText {
            id: tickerText
            objectName: ticker.textObjectName
            readonly property rect inkBounds: lineMetrics.tightBoundingRect
            x: ticker.overflow > 0 ? -ticker.offset
                : ticker.alignShortRight ? Math.max(0,ticker.width-width*ticker.xStretch*ticker.textScale)
                : ticker.centerShortText ? Math.max(0,(ticker.width-width*ticker.xStretch*ticker.textScale)/2) : 0
            scale: ticker.textScale
            transformOrigin: Item.TopLeft
            y: ticker.height/2 - (baselineOffset + inkBounds.y + inkBounds.height/2)*scale
            transform: Scale { xScale: ticker.xStretch }
            text: ticker.motionAllowed
                ? (ticker.richText.replace(/<br\s*\/?>/gi," ") || root.escapeHtml(ticker.singleLine))
                : root.escapeHtml(ticker.pages[Math.min(ticker.pageIndex,ticker.pages.length-1)])
            textFormat: Text.StyledText
            font: ticker.font
            color: ticker.color
            wrapMode: Text.NoWrap
        }
    }

    // Match the user-provided wanted-star palette and hollow/filled states.
    // These presentation states come from confirmed facts, never pixel sampling.
    readonly property color wantedWhite: "#FFFFFF"
    readonly property color wantedGrey: "#999999"
    readonly property color wantedRed: "#ED2939"
    readonly property color supportAlertInk: "#D7635F"
    readonly property color wantedInactive: "#3B3B3B"
    readonly property var wantedStyleObj: displayedStatus && displayedStatus.wantedStyle
        && reportedFact(displayedStatus.wantedStyle) !== null
        ? displayedStatus.wantedStyle : null
    readonly property string wantedDisplayState: displayedStatus && displayedStatus.action ? String(displayedStatus.action.state) : wantedStyleObj ? String(wantedStyleObj.state || "")
        : isVisualConfirmed ? "pursuit" : visualState === "lost" ? "visual_lost"
        : visualState === "reported" || visualState === "suspected" ? "reported" : "responding"
    readonly property bool wantedHeat: ["heat_known","heat_unknown"].indexOf(wantedDisplayState) >= 0
    readonly property bool wantedOutline: ["reported","heat_unknown"].indexOf(wantedDisplayState) >= 0
    readonly property color wantedTone: wantedDisplayState === "inactive" ? wantedInactive : wantedHeat ? wantedRed
        : ["pursuit","reported"].indexOf(wantedDisplayState) >= 0 ? wantedWhite : wantedGrey
    property real wantedPulse: 1
    property int wantedPulseStep: 0
    readonly property var wantedPulseLevels: [1.0, 0.5, 0.0, 0.5]
    readonly property bool wantedPulseActive: false
    onWantedPulseActiveChanged: {
        if (!wantedPulseActive) {
            wantedPulseStep = 0
            wantedPulse = 1
        }
    }
    Timer {
        id: wantedPulseTimer
        objectName: "wantedPulseTimer"
        interval: 250
        repeat: true
        running: root.wantedPulseActive
        onTriggered: {
            root.wantedPulseStep = (root.wantedPulseStep + 1) % root.wantedPulseLevels.length
            root.wantedPulse = root.wantedPulseLevels[root.wantedPulseStep]
        }
    }
    readonly property color wantedRailTone: wantedDisplayState === "visual_lost"
        ? Qt.rgba((153+102*wantedPulse)/255,(153+102*wantedPulse)/255,(153+102*wantedPulse)/255,1)
        : wantedTone
    function tintAlpha(color, alpha) {
        const c = Qt.darker(color, 1)
        return Qt.rgba(c.r,c.g,c.b,alpha)
    }
    // v1.1 board: #05080A 38% + blur 16 in Figma. The game video is a native
    // cutout QML cannot sample, so a solid fallback at the contract's 60% is used.
    readonly property color cPlateBg:       Qt.rgba(5/255,8/255,10/255,root.cardBackground)
    readonly property color cCaptionBg:     Qt.rgba(10/255,18/255,36/255,0.79)
    readonly property color cText2:         Qt.rgba(1,1,1,0.66)
    readonly property real  ageOpacity:     0.42
    readonly property color cThreatBg:      "#771818"
    readonly property color cPlateStroke:   tintAlpha(wantedRailTone,0.62)
    readonly property color cFrameStroke:   cPlateStroke
    readonly property color cCaptionStroke: Qt.rgba(1,1,1,0.22)
    readonly property color cDivider:       Qt.rgba(1,1,1,0.10)
    readonly property color cInkPrimary:    "#fafafa"
    readonly property color cInkSecondary:  "#C4C4C4"
    readonly property color cSourceText:    "#C4C4C4"
    readonly property color cInkMuted:      "#B5B9C0"
    readonly property color cInkStale:      "#B0B0B0"
    readonly property color cInkProvisional:"#7E8285"
    readonly property color cVisualLocked:  wantedWhite
    readonly property color cVisualLost:    wantedGrey
    readonly property color cSearch:        wantedGrey
    readonly property color cTracker:       wantedWhite
    readonly property color cTrackerBg:     Qt.rgba(1,1,1,0.06)
    readonly property color cTrackerBorder: Qt.rgba(1,1,1,0.24)
    readonly property color cRadioAccent:   wantedWhite
    readonly property color cRadioDraft:    wantedGrey
    readonly property color cNeutral:       wantedGrey
    readonly property color cDangerBg:      Qt.rgba(0.16,0.045,0.045,0.82)
    readonly property color cWarnBg:        cPlateBg

    // --- Helper functions for independent fact timing & formatting ---------
    function ageSec(updatedAt) {
        if (updatedAt === undefined || updatedAt === null || isNaN(updatedAt)) return -1
        return displayTimeSec - Number(updatedAt)
    }

    function isFreshEnough(updatedAt, maxSec) {
        const a = ageSec(updatedAt)
        return a >= 0 && a <= (maxSec !== undefined ? maxSec : factExpireSec)
    }

    function formatAge(updatedAt, shortMode) {
        const a = ageSec(updatedAt)
        if (a < 0) return ""
        const s = Math.floor(a)
        if (labelLocale && HudLanguage.base(labelLocale) !== "zh")
            return s < 1 ? message("now", (root.uiLocale==="zh-Hant"?"剛剛":qsTr("刚刚"))) : s >= 60 ? Math.floor(s/60) + " min" : s + " s"
        if (s < 1) return (root.uiLocale==="zh-Hant"?"剛剛":qsTr("刚刚"))
        if (s >= 60) return (root.uiLocale==="zh-Hant"?"%1分鐘前":qsTr("%1分钟前")).arg(Math.floor(s / 60))
        return qsTr("%1秒前").arg(s)
    }

    function ageInk(updatedAt) {
        const a = ageSec(updatedAt)
        if (a < 0) return cInkMuted
        if (a <= 3) return cInkPrimary
        const grey = 255 - Math.min(1, (a-3)/27)*102
        return Qt.rgba(grey/255,grey/255,grey/255,1)
    }

    function factValueInk(updatedAt, forceMuted) {
        const a = ageSec(updatedAt)
        const fade = Math.max(0, Math.min(1, (a-3)/Math.max(1, factExpireSec-3)))
        // Keep old reports readable on the user-selected translucent plate.
        const grey = (255 - (chineseCard ? 59 : 79)*fade)/255
        return Qt.rgba(grey,grey,grey,1)
    }

    function escapeHtml(str) {
        if (!str) return ""
        return String(str)
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/\r?\n/g, "<br/>")
    }

    function sourceLabel(src) {
        switch (src) {
        case "officer": return (root.uiLocale==="zh-Hant"?"警員目視":qsTr("警员目视"))
        case "witness": return (root.uiLocale==="zh-Hant"?"目擊來電":qsTr("目击来电"))
        case "cctv":    return (root.uiLocale==="zh-Hant"?"監控錄像":qsTr("监控录像"))
        case "tracker": return (root.uiLocale==="zh-Hant"?"追蹤器":qsTr("追踪器"))
        default:        return ""
        }
    }

    function sourceShortLabel(src) {
        switch (src) {
        case "officer": return (root.uiLocale==="zh-Hant"?"警員":qsTr("警员"))
        case "witness": return (root.uiLocale==="zh-Hant"?"來電":qsTr("来电"))
        case "cctv":    return (root.uiLocale==="zh-Hant"?"監控":qsTr("监控"))
        case "tracker": return (root.uiLocale==="zh-Hant"?"追蹤":qsTr("追踪"))
        default:        return ""
        }
    }

    // Reported facts are retained. Only freshness changes as time passes.
    // Expiration of a UI highlight must never imply that police forgot a fact.
    function reportedFact(value) {
        return value && value.updatedAt !== undefined && ageSec(value.updatedAt) >= 0 ? value : null
    }
    readonly property var visualObj: displayedStatus && displayedStatus.visual && displayedStatus.visual.state
                                      ? reportedFact(displayedStatus.visual) : null
    readonly property var searchObj: displayedStatus && displayedStatus.search && displayedStatus.search.state
                                      ? reportedFact(displayedStatus.search) : null
    readonly property string visualState: visualObj ? String(visualObj.state) : ""
    readonly property bool visualStale: visualObj !== null && !visualObj.native && !isFreshEnough(visualObj.updatedAt)
    readonly property bool isVisualConfirmed: !visualStale && (visualState === "visual" || visualState === "regained")
    readonly property bool isVisualLost: !visualStale && visualState === "lost"
    readonly property bool isStandDown: displayedStatus && displayedStatus.action
        ? displayedStatus.action.state === "inactive" : searchObj !== null && searchObj.state === "standdown"
    readonly property color visualAccent: wantedRailTone
    readonly property string visualIconState: wantedDisplayState === "inactive" ? ""
        : wantedHeat ? "reported" : wantedDisplayState === "reported" && !visualObj
        ? (visualState === "suspected" ? "suspected" : "reported") : visualState
    readonly property string visualStateLabel: {
        switch (visualState) {
        case "visual": return message("visual", (root.uiLocale==="zh-Hant"?"目視追捕":qsTr("目视追捕")))
        case "regained": return message("regained", (root.uiLocale==="zh-Hant"?"重新目視":qsTr("重新目视")))
        case "lost": return message("lost", (root.uiLocale==="zh-Hant"?"失去目視":qsTr("失去目视")))
        case "reported": return message("reported", (root.uiLocale==="zh-Hant"?"接到報案":qsTr("接到报案")))
        case "suspected": return message("suspected", (root.uiLocale==="zh-Hant"?"疑似發現":qsTr("疑似发现")))
        default: return visualObj && visualObj.detail ? String(visualObj.detail)
                       : searchObj ? (isStandDown ? (root.uiLocale==="zh-Hant"?"各單位撤回":qsTr("各单位撤回")) : (root.uiLocale==="zh-Hant"?"搜索通報":qsTr("搜索通报"))) : ""
        }
    }
    readonly property string visualHeadline: visualStateLabel
    readonly property string searchLabel: {
        if (!searchObj) return ""
        switch (searchObj.state) {
        case "active": return message("active", (root.uiLocale==="zh-Hant"?"搜尋中":qsTr("搜寻中")))
        case "ordered": return message("ordered", (root.uiLocale==="zh-Hant"?"已下達搜索指令":qsTr("已下达搜索指令")))
        case "standdown": return message("standdown", (root.uiLocale==="zh-Hant"?"已下達撤回指令":qsTr("已下达撤回指令")))
        default: return searchObj.label || ""
        }
    }
    // Merge compatible simultaneous reports, preserving distinct clocks when
    // the reports were made at different times. Never imply search from sight loss.
    readonly property bool mergeSearch: visualObj !== null && searchObj !== null
        && searchObj.state === "active" && visualState === "lost"
    readonly property bool searchSharesClock: mergeSearch && visualObj.updatedAt === searchObj.updatedAt
    readonly property real primaryStatusUpdatedAt: displayedStatus && displayedStatus.action ? displayedStatus.action.updatedAt : wantedStyleObj && (wantedHeat || !visualObj)
        ? wantedStyleObj.updatedAt : visualObj ? visualObj.updatedAt : -1
    function actionLabel(action) {
        // The worker sends both a stable action state and a Chinese display
        // fallback. Resolve known states here so runtime locale changes work.
        switch (action.state) {
        case "heat_known": return (root.uiLocale==="zh-Hant"?"區域警戒 · 特徵已知":qsTr("区域警戒 · 特征已知"))
        case "heat_unknown": return (root.uiLocale==="zh-Hant"?"區域警戒 · 特徵未知":qsTr("区域警戒 · 特征未知"))
        case "inactive": return (root.uiLocale==="zh-Hant"?"各單位撤回":qsTr("各单位撤回"))
        case "responding": return (root.uiLocale==="zh-Hant"?"正在響應":qsTr("正在响应"))
        case "reported": return visualState === "suspected" ? (root.uiLocale==="zh-Hant"?"疑似發現":qsTr("疑似发现")) : (root.uiLocale==="zh-Hant"?"接到報案":qsTr("接到报案"))
        case "pursuit": return visualState === "regained" ? (root.uiLocale==="zh-Hant"?"重新目視":qsTr("重新目视")) : (root.uiLocale==="zh-Hant"?"目視追捕":qsTr("目视追捕"))
        case "visual_lost": return searchObj && ["active","ordered"].indexOf(searchObj.state) >= 0
            ? (root.uiLocale==="zh-Hant"?"失去目視 · 搜尋中":qsTr("失去目视 · 搜寻中")) : (root.uiLocale==="zh-Hant"?"失去目視":qsTr("失去目视"))
        default: return String(action.label || "")
        }
    }
    readonly property string headerLabel: displayedStatus && displayedStatus.action ? actionLabel(displayedStatus.action) : wantedHeat
        ? (wantedDisplayState === "heat_known" ? (root.uiLocale==="zh-Hant"?"區域警戒 · 特徵已知":qsTr("区域警戒 · 特征已知")) : (root.uiLocale==="zh-Hant"?"區域警戒 · 特徵未知":qsTr("区域警戒 · 特征未知")))
        : visualHeadline + (mergeSearch ? " · " + searchLabel : "") || (wantedStyleObj
            ? wantedDisplayState === "reported" ? (root.uiLocale==="zh-Hant"?"接到報案":qsTr("接到报案")) : wantedDisplayState === "inactive" ? qsTr("未激活") : (root.uiLocale==="zh-Hant"?"正在響應":qsTr("正在响应")) : "")

    readonly property var trackerObj: displayedStatus && displayedStatus.tracker && displayedStatus.tracker.state
                                       ? reportedFact(displayedStatus.tracker) : null
    readonly property bool trackerLost: trackerObj !== null && trackerObj.state === "lost"
    readonly property bool trackerStale: trackerObj !== null && !isFreshEnough(trackerObj.updatedAt)
    readonly property bool trackerMuted: trackerLost || trackerStale
    readonly property bool trackerHasNewLoc: trackerObj !== null && trackerObj.hasNewLocation === true
    readonly property string trackerLabel: trackerStale
        ? (trackerLost ? (root.uiLocale==="zh-Hant"?"信號丟失（舊通報）":qsTr("信号丢失（旧通报）")) : trackerObj.state === "restored" ? (root.uiLocale==="zh-Hant"?"信號恢復（舊通報）":qsTr("信号恢复（旧通报）")) : (root.uiLocale==="zh-Hant"?"追蹤信號（舊通報）":qsTr("追踪信号（旧通报）")))
        : trackerObj ? String(trackerObj.label ||
        (trackerLost ? (root.uiLocale==="zh-Hant"?"追蹤信號已丟失":qsTr("追踪信号已丢失")) : trackerObj.state === "restored" ? (root.uiLocale==="zh-Hant"?"追蹤信號已恢復":qsTr("追踪信号已恢复")) : (root.uiLocale==="zh-Hant"?"追蹤信號正常":qsTr("追踪信号正常")))) : ""
    function locationForDisplay(value) {
        if (!value) return null
        const fact = value.displayLocation !== undefined ? value.displayLocation : value.location
        if (!fact || !String(fact.place || "").trim() || !reportedFact(fact)) return null
        if (fact.kind==="incident" || fact.kind==="lastTracked") return fact
        const role = fact.role || "reported"
        const deployment = fact.kind === "deployment" || ["unit_destination","police_destination",
            "deployment_destination","support_destination","search_area","police_search_area",
            "roadblock_site","business_lockdown_area","unit_area","police_operating_area",
            "police_road_closure","police_breach_target","unit_search_area","unit_response_area",
            "police_watch_area","police_response_site","perimeter_area","road_closure",
            "roadblock_location","police_operation","verification_area","unit_position",
            "unit_location","police_position"].indexOf(role) >= 0
        if (!deployment && fact.kind !== "known" && ["reported","observed","last_seen","last_sighting",
            "last_reported","possible_sighting","possible_vicinity","recorded_sighting","last_reported_vicinity",
            "nearby","last_seen_generic_site","possible_presence","outside","beyond","suspect_at_large_area",
            "camera_sighting","entered_area","reported_inside","caller_reported","alarm_site","relative_position",
            "possible_location","incident","incident_site","last_reported_incident_site","possible_incident_site"].indexOf(role) < 0) return null
        // Direct sight suppresses known-location history, never police deployment.
        const visual = value.visual
        if (!deployment && visual && ["visual","regained"].indexOf(visual.state) >= 0
            && visual.timeScope !== "historical" && reportedFact(visual)
            && !(value.wantedStyle && ["heat_known","heat_unknown","inactive"].indexOf(value.wantedStyle.state)>=0)) {
            const point = value.deploymentLocation
            return point && reportedFact(point) && String(point.place || "").trim()
                ? Object.assign({},point,{kind:"deployment"}) : null
        }
        return Object.assign({},fact,{kind: deployment ? "deployment" : "known"})
    }
    readonly property var locationObj: locationForDisplay(displayedStatus)
    readonly property var mobilityObj: displayedStatus && displayedStatus.mobility && (displayedStatus.mobility.description || displayedStatus.mobility.mode)
                                        ? reportedFact(displayedStatus.mobility) : null
    function factText(label, original, key) {
        return HudLanguage.factText(cardLocale, label, original, key)
    }
    function locationText(fact) {
        return fact ? factText(fact.place, fact.placeLabelEn) : ""
    }
    function mobilityPaintText(fact) {
        return fact ? factText(fact.colorLabel, fact.colorLabelEn, fact.colorKey) : ""
    }
    function mobilityText(fact) {
        if (!fact) return (root.uiLocale==="zh-Hant"?"未知車輛":qsTr("未知车辆"))
        if (cardLocale === "zh-Hans" && fact.description) return String(fact.description)
        if (fact.mode === "foot") return qsTr("徒步")
        if (isAirborne(fact) && !fact.model && !fact.vehicleClass) return (root.uiLocale==="zh-Hant"?"空中移動":qsTr("空中移动"))
        const modes = {motorcycle: "Motorcycle", bicycle: "Bicycle",
            aircraft: "Aircraft", boat: "Boat", parachute: "Parachute", swimming: "Swimming",
            train: "Train", vehicle: "Vehicle"}
        const descriptor = ["branded","wrapped","multi-colored","brightly colored",
            "dark colored","light colored"].indexOf(fact.colorKey) >= 0
        const kind = factText(fact.model, fact.modelEn, fact.modelKey)
            || factText(fact.vehicleClass, fact.vehicleClassEn, fact.vehicleClassKey)
            || (fact.descriptionEn ? factText(fact.description, fact.descriptionEn)
                : modes[fact.mode] ? factText(fact.description, modes[fact.mode])
                : String(fact.description || (root.uiLocale==="zh-Hant"?"未知車輛":qsTr("未知车辆"))))
        return [factText(fact.movementDetail, fact.movementDetailEn),
            factText(fact.modifier, fact.modifierEn), descriptor ? mobilityPaintText(fact) : "",
            fact.model ? factText(fact.era, fact.eraEn) : "", kind]
            .filter((text, index, values) => text && values.indexOf(text) === index).join(" · ")
    }
    function isAirborne(fact) {
        return !!fact && (fact.mode === "airborne" || fact.reportedMode === "airborne")
    }
    readonly property string mobilityLabel: !mobilityObj && vehicleKnown ? (root.uiLocale==="zh-Hant"?"車輛已識別":"车辆已识别") : mobilityText(mobilityObj)
    readonly property var appearanceItems: {
        if (!displayedStatus) return []
        const candidates = inputPeople(displayedStatus)
        return candidates.filter(item => item && (item.description || item.marking || item.known === true
            || item.identityConfirmed === true) && reportedFact(item) !== null)
    }
    // Kept for existing single-report callers; all rendering uses the list.
    readonly property var appearanceObj: appearanceItems.length > 0 ? appearanceItems[0] : null
    readonly property var clothingRows: {
        const rows = [], labels = {top: (root.uiLocale==="zh-Hant"?"上裝":qsTr("上装")), bottom: (root.uiLocale==="zh-Hant"?"下裝":qsTr("下装")), fullBody: qsTr("全身"), headgear: (root.uiLocale==="zh-Hant"?"頭部":qsTr("头部"))}
        for (const person of (displayedStatus && displayedStatus.clothing || [])) {
            const parts = person.parts || {}
            // A full outfit occupies the torso/legs region. A newer separate
            // garment supersedes it; it never creates a fourth clothing row.
            const outfit = reportedFact(parts.fullBody)
            const separates = [parts.top,parts.bottom].filter(p => reportedFact(p) !== null)
            const useOutfit = outfit && separates.every(p => Number(p.updatedAt) <= Number(outfit.updatedAt))
            for (const key of (useOutfit ? ["headgear","fullBody"] : ["headgear","top","bottom"])) {
                const part = person.parts ? person.parts[key] : null
                if (!part || !part.description || reportedFact(part) === null) continue
                rows.push({part: key, label: labels[key], subjectId: person.subjectId,
                    description: factText(part.type, part.typeEn, part.typeKey), colorKey: part.colorKey || "",
                    colorLabel: factText(part.colorLabel, part.colorEn, part.colorKey), updatedAt: part.updatedAt})
            }
        }
        return rows
    }
    function appearanceColumnKey(person, source) {
        return person.subjectId !== "unattributed" ? person.subjectId
            : "unattributed:" + source
    }
    readonly property var appearanceColumns: {
        const columns = appearanceItems.map(p => Object.assign({}, p,
            {rows: [], columnKey: appearanceColumnKey(p,"appearance")}))
        for (const person of (displayedStatus && displayedStatus.clothing || [])) {
            const rows = clothingRows.filter(r => r.subjectId === person.subjectId)
            if (!rows.length) continue
            const found = columns.find(p => p.subjectId === person.subjectId
                && (person.subjectId !== "unattributed" || appearanceItems.filter(x => x.subjectId !== "unattributed").length < 2 || person.reportId && p.reportId === person.reportId))
            if (found) found.rows = rows
            else columns.push(Object.assign({}, person, {rows: rows, columnKey: appearanceColumnKey(person,"clothing"),
                updatedAt: Math.min(...rows.map(r => r.updatedAt))}))
        }
        const rank = {suspect_a: 0, suspect_b: 1, suspect_single: 2, jason_duval: 3, lucia_caminos: 4}
        const people = columns.filter(p => p.subjectId !== "suspect_c")
            .sort((a,b) => (rank[a.subjectId] ?? 5) - (rank[b.subjectId] ?? 5))
        // The engine may label one suspect's reports differently (suspect_single,
        // unattributed, separate report ids). Without evidence of two people, the
        // garments belong under that person's appearance line in one column.
        const generic = ["unattributed", "suspect_single", "inherit_composed_subject"]
        const named = people.map(p => String(p.subjectId)).filter((id,i,a) => generic.indexOf(id) < 0 && a.indexOf(id) === i)
        const several = suspectsObj !== null && (suspectsObj.state === "multiple" || suspectsObj.state === "split")
        // Two different descriptions stay apart: they may be two people.
        const described = people.filter(p => appearanceText(p).length > 0)
        if (people.length > 1 && !several && named.length <= 1 && described.length <= 1) {
            const lead = people.find(p => generic.indexOf(String(p.subjectId)) < 0)
                || people.find(p => appearanceText(p).length) || people[0]
            const rows = {}
            for (const p of people) for (const r of p.rows)
                if (!rows[r.part] || Number(r.updatedAt) >= Number(rows[r.part].updatedAt)) rows[r.part] = r
            const order = ["headgear","top","fullBody","bottom"]
            const merged = Object.assign({}, lead, {rows: order.filter(k => rows[k]).map(k => rows[k])})
            if (!appearanceText(merged).length) {
                const described = people.find(p => appearanceText(p).length)
                if (described) Object.assign(merged, {description: described.description, descriptionEn: described.descriptionEn,
                    marking: described.marking, markingEn: described.markingEn})
            }
            return [merged]
        }
        // Radio describes a suspect first, then that suspect's clothes. When the engine
        // leaves the clothes unowned, give them to the person whose description came
        // last before them (within 15 s, if that person has no clothes yet). Otherwise
        // the garments would become a third column and drop out of the two shown.
        const owned = people.filter(p => !(p.subjectId === "unattributed" && !appearanceText(p).length && p.rows.length))
        for (const loose of people.filter(p => owned.indexOf(p) < 0)) {
            const at = Number(loose.updatedAt)
            const before = owned.filter(p => appearanceText(p).length && !p.rows.length
                && Number(p.updatedAt) <= at && at - Number(p.updatedAt) <= 15)
                .sort((x,y) => Number(y.updatedAt) - Number(x.updatedAt))[0]
            if (before) before.rows = loose.rows
            else owned.push(loose)
        }
        return owned.slice(0,2)
    }
    readonly property int clothingRowCount: Math.min(3,Math.max(0,...appearanceColumns.map(p => p.rows.length)))
    readonly property real personColumnWidth: (statusContent.width - (appearanceColumns.length > 1 ? 24 : 0))
        / Math.min(2, Math.max(1, appearanceColumns.length))
    CardMetrics { id: clothingMetrics; font.pixelSize: root.pxBody; typeWeight: root.bodyWeight }
    function clothingBandHeight(key) {
        return Math.ceil(clothingMetrics.height + 2)
    }
    function clothingInk(part) {
        const hue = vehiclePaint[part.colorKey] || {"khaki":"#C8B887","heather grey":"#BDC1C8"}[part.colorKey]
        if (!hue) return factValueInk(part.updatedAt, false)
        const color = Qt.darker(hue,1), level = 1-0.23*Math.max(0,Math.min(1,(ageSec(part.updatedAt)-3)/Math.max(1,factExpireSec-3)))
        return Qt.rgba(color.r*level,color.g*level,color.b*level,1)
    }
    function appearanceSubjectLabel(item) {
        if (item.identityConfirmed === true && String(item.name || "").trim()) {
            if (item.subjectId === "jason_duval" || item.name === "杰森·杜瓦尔") return (root.uiLocale==="zh-Hant"?"傑森":qsTr("杰森"))
            if (item.subjectId === "lucia_caminos" || item.name === "露西娅·卡米诺斯") return (root.uiLocale==="zh-Hant"?"露西婭":qsTr("露西娅"))
            return factText(item.name, item.nameEn)
        }
        switch (item.subjectId) {
        case "suspect_a": return qsTr("嫌犯 A")
        case "suspect_b": return qsTr("嫌犯 B")
        case "suspect_single": return qsTr("嫌犯")
        default: return qsTr("嫌疑人")
        }
    }
    function appearanceSubjectInk(item) {
        if (item.dyeMarked === true || String(item.marking || "").indexOf("染料") >= 0) return dyeTitleInk(item)
        if (item.identityConfirmed === true) {
            if (item.subjectId === "lucia_caminos") return "#81E4E3"
            if (item.subjectId === "jason_duval") return "#F2C26B"
        }
        return cInkSecondary
    }
    function dyeTitleInk(item) {
        const age = ageSec(item.markingUpdatedAt ?? item.updatedAt)
        const level = 0.88 + 0.12*Math.exp(-Math.max(0,age)/45)
        return Qt.rgba(level,79/255*level,216/255*level,1)
    }
    function appearanceText(item) {
        const label = item.description ? factText(item.description, item.descriptionEn)
            : factText(item.marking, item.markingEn)
        return tidyIdentity(label) || (item.known === true || item.identityConfirmed === true ? qsTr("已知外貌") : "")
    }
    // The engine appends every reported attribute, so one person can read
    // "拉丁裔女性 · 健壮体型 · 女性 · 30多岁". Drop repeated or contained words
    // ("女性" inside "拉丁裔女性") and order them ethnicity/gender, age, then the rest.
    function tidyIdentity(text) {
        const tokens = String(text || "").split(/\s*[·,，、]\s*/).map(t => t.trim()).filter(t => t.length > 0)
        const kept = tokens.filter((t,i) => tokens.indexOf(t) === i
            && !tokens.some(o => o !== t && o.length > t.length && o.indexOf(t) >= 0))
        const rank = t => /(男|女|남성|여성|남자|여자|\bmale\b|\bfemale\b|\bman\b|\bwoman\b)/i.test(t) ? 0
            : /(\d+\s*(多岁|岁|대|s\b)|年轻|中年|老年|젊은|중년|노년|young|middle.aged|elderly)/i.test(t) ? 1 : 2
        return kept.map((t,i) => ({t: t, i: i})).sort((a,b) => rank(a.t)-rank(b.t) || a.i-b.i)
            .map(x => x.t).join(" · ")
    }
    readonly property var threatObj: displayedStatus && displayedStatus.threat && displayedStatus.threat.label
                                      ? reportedFact(displayedStatus.threat) : null
    readonly property var suspectsObj: displayedStatus && displayedStatus.suspects
        && ["identified", "multiple", "split"].indexOf(displayedStatus.suspects.state) >= 0
        ? reportedFact(displayedStatus.suspects) : null
    readonly property string locationKind: !locationObj ? "reported"
        : ["destination", "departure_location", "passed", "incident"].indexOf(locationObj.role) >= 0 ? locationObj.role
        : locationObj.source === "tracker" ? "tracker"
        : locationObj.source === "cctv" ? "cctv" : isVisualLost ? "last" : "reported"
    readonly property string locationLabel: locationObj && locationObj.kind === "deployment" ? (root.uiLocale==="zh-Hant"?"警力部署點":qsTr("警力部署点")) : qsTr("已知位置")
    readonly property bool locationIsLastSeen: locationKind === "last"
    readonly property bool freshSensorLocation: locationObj !== null && isFreshEnough(locationObj.updatedAt)
        && (locationKind === "tracker" || locationKind === "cctv")
    readonly property color locationAccent: freshSensorLocation ? cTracker
        : locationIsLastSeen ? cInkSecondary : cInkMuted
    // Paint hues are lifted for legibility on the charcoal plate. They encode
    // the reported color family, not a sampled or guessed in-game RGB value.
    readonly property var vehiclePaint: ({
        "black": "#A6AAB2", "dark grey": "#A9ADB5", "grey": "#BDC1C8",
        "light grey": "#D9DCE1", "white": "#FAFAFA", "silver": "#D2D6DE",
        "dark silver": "#B2B9C6", "blue": "#83B9FF", "dark blue": "#8CA7EA",
        "light blue": "#9FD9F5", "green": "#90D595", "bright green": "#A3EB8B",
        "red": "#F28B86", "dark red": "#D69594", "bright red": "#FF9E8F",
        "orange": "#F2AD71", "dark orange": "#DCA478", "bright orange": "#FFC078",
        "yellow": "#E8D17A", "bright yellow": "#FAE78C", "gold": "#DFC384",
        "brown": "#C8A68A", "beige": "#DED0B5", "pink": "#F0A2C5", "purple": "#C6A7EB"
    })
    function mobilityColor(fact) {
        if (!fact) return cInkSecondary
        const hue = vehiclePaint[fact.colorKey || ""]
        if (!hue) return factValueInk(fact.updatedAt, false)
        const color = Qt.darker(hue,1), level = factValueInk(fact.updatedAt,false).r
        return Qt.rgba(color.r*level,color.g*level,color.b*level,1)
    }
    readonly property color mobilityInk: mobilityColor(mobilityObj)
    // Keep native stages in the snapshot, but use one vocabulary for the
    // displayed label, glyph, emphasis and ordering.
    function unitKey(item) { return HudLanguage.unitId(item) }
    function isRoadblockUnit(unit) {
        return unitKey({unit: unit}) === "roadblock"
    }
    function supportPhase(stage, unit, direction) {
        if (direction === "outbound" && ["withdrawn","unavailable"].indexOf(stage)<0)
            return "outbound_order"
        if (isRoadblockUnit(unit) && (stage === "deploying" || stage === "on_scene")) return "on_scene"
        switch (stage) {
        case "requested": case "ordered": case "authorized":
        case "dispatched": case "expected": return isRoadblockUnit(unit) ? "pending" : "incoming"
        case "deploying": return isRoadblockUnit(unit) ? "on_scene" : "incoming"
        case "en_route": case "arriving": return "incoming"
        case "withdrawing": case "returning": return "leaving"
        case "refueling": case "unavailable": return "unavailable"
        default: return stage
        }
    }
    // Header badge uses the existing wanted-star state, colour and fill rules.
    readonly property string statusBadgeKey: wantedHeat ? wantedDisplayState
        : wantedDisplayState === "pursuit" ? "pursuit"
        : wantedDisplayState === "visual_lost" ? "visual_lost"
        : wantedDisplayState === "reported" ? "reported"
        : wantedDisplayState === "inactive" ? "inactive" : "responding"
    function statusBadgeText() {
        switch (statusBadgeKey) {
        case "pursuit": return message("pursuit", qsTr("追捕", "韩版警情短标签"))
        case "visual_lost": return message("lost", (root.uiLocale==="zh-Hant"?"失去目視":qsTr("失去目视")))
        case "reported": return message("reported", (root.uiLocale==="zh-Hant"?"接到報案":qsTr("接到报案")))
        case "heat_known": case "heat_unknown": return message("area_alert", (root.uiLocale==="zh-Hant"?"區域警戒":qsTr("区域警戒")))
        case "inactive": return message("inactive", qsTr("未激活"))
        default: return message("responding", (root.uiLocale==="zh-Hant"?"正在響應":qsTr("正在响应")))
        }
    }
    // When the badge already names the first state, leave room for the
    // second state at full size. Keep headerLabel intact for state matching.
    readonly property string headerTitle: (wantedHeat || (chineseCard && headerLabel.startsWith(statusBadgeText() + " · ")))
        && headerLabel.indexOf(" · ") >= 0
        ? headerLabel.slice(headerLabel.indexOf(" · ")+3) : headerLabel
    // v1.1 support label (D): stroke colour by risk, white glyph, no circle.
    function stageIconName(stage, unit, direction) {
        switch (supportPhase(stage,unit,direction)) {
        case "incoming": return "stage-incoming"
        case "on_scene": return "stage-on-scene"
        case "leaving": case "withdrawn": case "outbound_order": return "stage-leaving"
        case "unavailable": return "stage-unavailable"
        case "deploying": return "stage-deploying"
        default: return "stage-pending"
        }
    }
    function stageTone(stage, unit, direction) {
        switch (supportPhase(stage,unit,direction)) {
        case "on_scene": return "#B5452E"
        case "leaving": case "withdrawn": case "outbound_order": return "#4E6E62"
        case "unavailable": return "#3A3F46"
        default: return "#94701A"
        }
    }
    function locationIconName(fact) {
        const src = fact ? String(fact.source || "") : ""
        return src === "cctv" ? "clue-cctv" : src === "tracker" ? "clue-tracker" : "clue-location"
    }
    function speakerIcon(role) {
        return role === "dispatcher" ? "speaker-dispatcher" : role === "officer" ? "speaker-officer"
            : role === "air_dispatch" ? "speaker-air" : role === "military" ? "speaker-military"
            : role === "air_unit" ? "speaker-air-unit" : "speaker-radio"
    }
    // Suspect row: count label when reported, otherwise the generic heading.
    readonly property string appearanceHeadingText: headingFromPerson ? personTitle(appearanceColumns[0]) : suspectsObj
        ? (suspectsObj.label ? suspectLabel(suspectsObj)
            : suspectsObj.state === "multiple" || suspectsObj.state === "split" ? qsTr("多名嫌犯") : qsTr("嫌疑人"))
        : qsTr("嫌疑人")
    readonly property bool appearanceHeadingCount: suspectsObj !== null
        && (suspectsObj.state === "multiple" || suspectsObj.state === "split" || !!suspectsObj.label)
    // Person line 2: identity and every reported garment in one sliding line.
    // Person title: the reported appearance when known ("백인 남성 · 30대"),
    // otherwise the original label (qsTr("嫌疑人"), "용의자 A", confirmed name).
    function personTitle(p) {
        return p ? appearanceSubjectLabel(p) : ""
    }
    // The suspect row always keeps its heading (qsTr("嫌疑人") / count) so the card keeps the
    // measured detail sections of tests/qml; the known appearance becomes the person title.
    readonly property bool headingFromPerson: false
    function personTitleShown(p, slot) {
        // Side-by-side columns share one title line: when any column is named
        // (嫌犯 B), an unnamed column shows its generic title so both identity lines align.
        const named = q => q.identityConfirmed === true && !!String(q.name || "").trim()
            || ["suspect_a","suspect_b"].indexOf(q.subjectId) >= 0
        return !(headingFromPerson && slot === 0) && (named(p) || p.dyeMarked === true || String(p.marking || "").indexOf("染料") >= 0
            || peopleColumns > 1 && appearanceColumns.some(named))
    }
    // Height of one person block: name (unless generic) + appearance line (icon) + one row per garment.
    function personBlockHeight(p, slot) {
        if (!p) return 0
        const line = Math.max(clueIconSize, Math.ceil(clothingMetrics.height*root.cardTextScale(root.pxBody)))
        const parts = [personTitleShown(p, slot) ? Math.ceil(headingMetrics.height) : 0, appearanceText(p).length ? line : 0,
                       p.rows.length ? p.rows.length*(clothingBandHeight("")+2)-2 : 0].filter(h => h > 0)
        return parts.reduce((a,b) => a+b, 0) + 2*Math.max(0, parts.length-1)
    }
    // Two or more people sit side by side (two columns, original layout); one person uses the full row.
    readonly property int peopleColumns: appearanceColumns.length >= 2 ? 2 : 1
    function personOffset(slot) {
        let y = 0
        const rows = Math.floor(slot/peopleColumns)
        for (let r = 0; r < rows; ++r) {
            let h = 0
            for (let i = r*peopleColumns; i < Math.min((r+1)*peopleColumns, appearanceColumns.length); ++i)
                h = Math.max(h, personBlockHeight(appearanceColumns[i], i))
            if (h > 0) y += h + 8
        }
        return y
    }
    function personLine(item) {
        const parts = [appearanceText(item)].concat((item.rows || [])
            .map(row => row.description))
            .filter(text => String(text).trim().length > 0)
        return parts.filter((text,index,array) => array.indexOf(text) === index).join(" · ")
    }
    function stageGlyph(stage, unit, direction) {
        switch (supportPhase(stage,unit,direction)) {
        case "pending": return "◷"
        case "incoming": return "→"
        case "on_scene": return "▲"
        case "leaving": case "outbound_order": return "↶"
        case "withdrawn": return "⊘"
        case "unavailable": return "⊘"
        case "deploying": return "»"
        default: return "·"
        }
    }
    function supportGroup(item) {
        const k=unitKey(item)
        return k==="roadblock"?3:["jet","air_unit"].includes(k)?2:["military","tank"].includes(k)?1:0
    }
    function supportUnitName(item) {
        const tw=root.uiLocale==="zh-Hant"
        const extra={police:"警力",jet:tw?"戰鬥機":"战斗机",sniper:tw?"狙擊組":"狙击组",rappel:tw?"繩降組":"绳降组",swat:"SWAT",military:tw?"軍方增援":"军方增援"}
        if(extra[unitKey(item)])return extra[unitKey(item)]
        switch (unitKey(item)) {
        case "air_unit": return message("air_unit", (root.uiLocale==="zh-Hant"?"空中單位":qsTr("空中单位")))
        case "swat": return message("swat", qsTr("特警"))
        case "tactical": return message("tactical", (root.uiLocale==="zh-Hant"?"戰術單位":qsTr("战术单位")))
        case "noose": return message("noose", (root.uiLocale==="zh-Hant"?"國安局":qsTr("国安局")))
        case "military": return message("military", (root.uiLocale==="zh-Hant"?"軍方":qsTr("军方")))
        case "tank": return message("tank", qsTr("坦克"))
        case "roadblock": return message("roadblock", qsTr("路障"))
        case "k9": return message("k9", qsTr("警犬"))
        case "maritime": return message("maritime", (root.uiLocale==="zh-Hant"?"水上單位":qsTr("水上单位")))
        case "coast_guard": return message("coast_guard", (root.uiLocale==="zh-Hant"?"海岸警衛隊":qsTr("海岸警卫队")))
        default: return item.unit || message("support", qsTr("支援"))
        }
    }
    function stageLabel(item) {
        const unit = unitKey(item), name = supportUnitName(item)
        const phase = supportPhase(item.stage,unit,item.direction)
        if (item.additional === true && item.noticeOnly === true)
            return message("additional", (root.uiLocale==="zh-Hant"?"請求追加%1":qsTr("请求追加%1")).arg(name), {unit:name})
        if (unit === "roadblock") {
            if (phase === "on_scene") return "路障已部署"
            if (phase === "pending") return message("roadblock_pending", qsTr("路障待部署"))
            if (phase === "on_scene") return message("roadblock_set", (root.uiLocale==="zh-Hant"?"路障已設置":qsTr("路障已设置")))
        }
        switch (phase) {
        case "outbound_order": case "leaving": return message("leaving", unit === "air_unit"
            ? qsTr("%1返航中").arg(name) : (root.uiLocale==="zh-Hant"?"%1撤離中":qsTr("%1撤离中")).arg(name), {unit:name})
        case "pending": return message(phase, qsTr("等待%1").arg(name), {unit:name})
        case "incoming": return message(phase, qsTr("%1在途").arg(name), {unit:name})
        case "on_scene": return message(phase, (root.uiLocale==="zh-Hant"?"%1已到場":qsTr("%1已到场")).arg(name), {unit:name})
        case "withdrawn": return message(phase, (root.uiLocale==="zh-Hant"?"%1已撤離":qsTr("%1已撤离")).arg(name), {unit:name})
        case "unavailable": return message(phase, qsTr("%1不可用").arg(name), {unit:name})
        case "deploying": return message(phase, qsTr("%1部署中").arg(name), {unit:name})
        case "reported": return ""
        default: return item.label || name
        }
    }
    function visibleSupportUnit(item) {
        return item && ["police","jet","sniper","rappel","air_unit","swat","tactical","noose","military","tank","roadblock","k9","maritime","coast_guard"].indexOf(unitKey(item)) >= 0
    }
    readonly property var availableDeploymentItems: {
        if (!status || !status.deployments) return []
        const ranks = {on_scene:0, incoming:1, deploying:1, pending:2,
                       reported:3, unavailable:4, outbound_order:5, leaving:5, withdrawn:6}
        return status.deployments.filter(function(item) {
            if (!item || !item.stage || item.stage === "reported" || !inputFact(item)) return false
            const until = Math.max(Number(item.updatedAt) + root.deploymentDurationSec,
                                  Number(root.deploymentHoldUntil[unitKey(item) + ":" + item.updatedAt] || 0))
            if (root.currentTimeSec > until) return false
            return true
        }).slice().sort(function(a, b) {
            return (ranks[root.supportPhase(a.stage,root.unitKey(a),a.direction)] ?? 99)
                 - (ranks[root.supportPhase(b.stage,root.unitKey(b),b.direction)] ?? 99)
        })
    }
    readonly property var availableSupportItems: availableDeploymentItems.concat(
        (status && status.deploymentPlans || []).filter(item => item && inputFact(item)
            && ageSec(item.updatedAt) <= root.deploymentDurationSec && item.stage !== "reported")
            .map(item => Object.assign({},item,{noticeOnly:true})))
    property var settledDeployments: []
    property var retainedDeploymentItems: []
    property var supportQueue: []
    property var supportNotice: null
    property var supportSeen: ({})
    property bool supportTransitionActive: false
    property real supportTransitionProgress: 0
    readonly property var deploymentItems: {
        const items = statusPresence.exiting ? retainedDeploymentItems
            : settledDeployments.filter(item => availableDeploymentItems.some(current => unitKey(current) === unitKey(item)))
        const groups = [null,null,null,null]
        for (const item of items) {
            const k=supportGroup(item), prev=groups[k]
            if (!prev || (unitKey(prev)==="police" && unitKey(item)!=="police") ||
                (unitKey(item)!=="police" && item.updatedAt>prev.updatedAt)) groups[k]=item
        }
        return groups.filter(v=>v!==null)
    }
    function supportKey(item) { return unitKey(item) + (item.noticeOnly ? ":plan" : "") }
    function supportSignature(item) { return supportKey(item)+":"+supportPhase(item.stage,unitKey(item),item.direction) }
    function settleSupport(item) {
        if (item.noticeOnly) return
        const old = settledDeployments.find(value => unitKey(value) === unitKey(item))
        if (JSON.stringify(old) === JSON.stringify(item)) return
        settledDeployments = settledDeployments.filter(old => unitKey(old) !== unitKey(item)).concat([item])
    }
    function synchronizeSupport() {
        if (!presentationReady) return
        if (!showStatus || !status || !Object.keys(status).length) {
            supportHold.stop(); supportTransition.stop(); supportTransitionActive = false
            supportNotice = null; supportQueue = []; supportSeen = ({}); settledDeployments = []
            refreshStatusPresentation(); return
        }
        const items = availableSupportItems, seen = Object.assign({},supportSeen)
        settledDeployments = settledDeployments.filter(old => availableDeploymentItems.some(item => unitKey(item) === unitKey(old)))
        supportQueue = supportQueue.filter(old => items.some(item => supportKey(item) === supportKey(old)))
        for (const item of items) {
            const signature = supportSignature(item), key = supportKey(item)
            if (seen[key] === signature) {
                if (supportNotice && supportSignature(supportNotice) === signature) supportNotice = item
                else if (supportQueue.some(old => supportKey(old) === key))
                    supportQueue = supportQueue.map(old => supportKey(old) === key ? item : old)
                else settleSupport(item)
                continue
            }
            seen[key] = signature
            if (!item.noticeOnly || ageSec(item.updatedAt) >= 2) {
                // Resuming an older snapshot must not replay a fresh notice.
                supportQueue = supportQueue.filter(old => supportKey(old) !== key)
                if (supportNotice && supportKey(supportNotice) === key) {
                    supportHold.stop(); supportTransition.stop(); supportTransitionActive = false
                    supportNotice = null; majorPresence.dismiss()
                }
                settleSupport(item)
            }
            else if (supportNotice && supportKey(supportNotice) === key && !supportTransitionActive) {
                supportNotice = item; supportHold.restart()
            } else supportQueue = supportQueue.filter(old => supportKey(old) !== key).concat([item])
        }
        for (const key of Object.keys(seen)) if (!items.some(item => supportKey(item) === key)) delete seen[key]
        supportSeen = seen
        if (supportNotice && !items.some(item => supportKey(item) === supportKey(supportNotice))) {
            supportHold.stop(); supportTransition.stop(); supportTransitionActive = false; supportNotice = null
        }
        beginSupportNotice()
        refreshStatusPresentation()
    }
    function beginSupportNotice() {
        if (supportNotice || !supportQueue.length) return
        supportNotice = supportQueue[0]; supportQueue = supportQueue.slice(1)
        refreshStatusPresentation(); supportHold.restart()
    }
    function transferSupport() {
        if (!supportNotice) return
        supportTransitionProgress = 0
        supportTransitionActive = !reducedMotion
        settleSupport(supportNotice)
        if (supportTransitionActive) supportTransition.restart()
        else finishSupportTransfer()
    }
    function finishSupportTransfer() {
        majorPresence.dismiss()
        supportTransitionActive = false; supportNotice = null
        refreshStatusPresentation(); beginSupportNotice()
    }
    Timer { id: supportHold; interval: 2000; onTriggered: root.transferSupport() }
    NumberAnimation {
        id: supportTransition; target: root; property: "supportTransitionProgress"; from: 0; to: 1
        duration: root.sideExitMs; easing.type: Easing.Linear; onFinished: root.finishSupportTransfer()
    }
    onAvailableDeploymentItemsChanged: Qt.callLater(synchronizeSupport)
    onAvailableSupportItemsChanged: Qt.callLater(synchronizeSupport)
    onShowStatusChanged: Qt.callLater(synchronizeSupport)

    ListModel { id: peopleModel; dynamicRoles: true }
    function personIndex(key) {
        for (let i=0; i<peopleModel.count; ++i)
            if (peopleModel.get(i).fact.columnKey === key) return i
        return -1
    }
    function syncPeopleModel() {
        const wanted = appearanceColumns.map(p => p.columnKey)
        for (let i=peopleModel.count-1; i>=0; --i) {
            const row=peopleModel.get(i)
            if (wanted.indexOf(row.fact.columnKey) < 0) {
                if (reducedMotion) peopleModel.remove(i)
                else peopleModel.setProperty(i,"retiring",true)
            }
        }
        appearanceColumns.forEach(function(person, slot) {
            const i=personIndex(person.columnKey), signature=JSON.stringify(person)
            if (i < 0) {
                // A replacement must not briefly expose a third column while
                // an old unattributed report is still fading out.
                if (peopleModel.count >= 2)
                    for (let j=peopleModel.count-1;j>=0;--j)
                        if (peopleModel.get(j).retiring) { peopleModel.remove(j); break }
                peopleModel.append({fact:person,signature:signature,retiring:false,activeSlot:slot})
            }
            else {
                if (peopleModel.get(i).signature !== signature) {
                    peopleModel.setProperty(i,"fact",person)
                    peopleModel.setProperty(i,"signature",signature)
                }
                peopleModel.setProperty(i,"activeSlot",slot)
                peopleModel.setProperty(i,"retiring",false)
                if (i !== slot) peopleModel.move(i,slot,1)
            }
        })
    }
    function finishPersonExit(key) {
        const i=personIndex(key)
        if (i>=0 && peopleModel.get(i).retiring) peopleModel.remove(i)
    }
    onAppearanceColumnsChanged: syncPeopleModel()

    // Keep delegates keyed by unit. A new phase updates the same chip; removed
    // units remain only for their 90ms fade, without changing reported facts.
    ListModel { id: deploymentModel; dynamicRoles: true }
    function deploymentIndex(unit) {
        for (let i = 0; i < deploymentModel.count; i++)
            if (unitKey(deploymentModel.get(i).fact) === unit) return i
        return -1
    }
    function syncDeploymentModel() {
        if (!deploymentModel) return
        const wanted = deploymentItems.map(item => unitKey(item))
        for (let i = deploymentModel.count-1; i >= 0; i--) {
            const row = deploymentModel.get(i)
            if (wanted.indexOf(unitKey(row.fact)) < 0) {
                if (reducedMotion) deploymentModel.remove(i)
                else if (!row.retiring) {
                    holdGeometry()
                    deploymentModel.setProperty(i, "retiring", true)
                }
            }
        }
        deploymentItems.forEach(function(item, position) {
            let index = deploymentIndex(unitKey(item))
            const signature = JSON.stringify(item)
            if (index < 0) {
                deploymentModel.insert(position, {fact: item, signature: signature, retiring: false, activeSlot: position})
            } else {
                if (deploymentModel.get(index).signature !== signature) {
                    deploymentModel.setProperty(index, "fact", item)
                    deploymentModel.setProperty(index, "signature", signature)
                }
                deploymentModel.setProperty(index, "retiring", false)
                deploymentModel.setProperty(index,"activeSlot",position)
                if (index !== position) deploymentModel.move(index,position,1)
            }
        })
    }
    function finishDeploymentExit(unit) {
        const index = deploymentIndex(unit)
        if (index >= 0 && deploymentModel.get(index).retiring) deploymentModel.remove(index)
    }
    onDeploymentItemsChanged: syncDeploymentModel()
    onReducedMotionChanged: {
        syncDeploymentModel()
        syncPeopleModel()
        if (reducedMotion) {
            wantedPulse = 1
            if (supportTransitionActive) { supportTransition.stop(); finishSupportTransfer() }
        }
    }
    Component.onCompleted: { presentationReady = true; refreshStatusPresentation(); synchronizeSupport(); syncDeploymentModel(); syncPeopleModel() }
    // Label (D): left 4 + icon 16 + gap 4 + text + right 6 (+1 rounding slack), stroke drawn inside.
    // Each support chip hugs its own label (icon 16 + gap 4 + label + 2*5 inset + 1 stroke slack).
    function deploymentChipWidth(item) { return item ? Math.ceil(depMetrics.advanceWidth(stageLabel(item)))+31 : 0 }
    // Left-packed flow: up to two chips per row, wrapping when the pair does not fit.
    function supportSlots(rowWidth) {
        const out = []; let x = 0, y = 0, inRow = 0
        for (const item of deploymentItems) {
            const w = supportGroup(item)===3 ? rowWidth : Math.min(rowWidth, deploymentChipWidth(item))
            if (inRow > 0 && (inRow >= 3 || x + 8 + w > rowWidth)) { x = 0; y += supportChipHeight + 8; inRow = 0 }
            const left = inRow ? x + 8 : 0
            out.push({x: left, y: y, w: w})
            x = left + w; inRow += 1
        }
        return out
    }
    readonly property real deploymentChipNaturalWidth: Math.ceil(Math.max(0,
        ...deploymentItems.map(item => Math.ceil(depMetrics.advanceWidth(stageLabel(item)))))+31)
    readonly property bool showDeploymentChip: deploymentItems.length > 0
    readonly property bool supportArrived: deploymentItems.some(item => item.stage === "on_scene")
    // A general identity report may refer to someone else. Keep its own age in
    // a quiet header badge only where the confirmed target has no spoken name.
    readonly property bool identityInAppearanceHeader: appearanceItems.some(person => person.identityConfirmed === true && !String(person.name || "").trim())
    readonly property bool showSuspectsChip: false
    readonly property bool threatConfirmed: threatObj !== null && threatObj.certainty === "confirmed"
    function suspectLabel(fact) {
        switch (fact?.label) {
        case "警方已确认身份": return (root.uiLocale==="zh-Hant"?"警方已確認身份":qsTr("警方已确认身份"))
        case "嫌犯分头行动": return (root.uiLocale==="zh-Hant"?"嫌犯分頭行動":qsTr("嫌犯分头行动"))
        case "多名嫌犯": return qsTr("多名嫌犯")
        default: return fact ? factText(fact.label, fact.labelEn) : ""
        }
    }
    function threatLabel(fact) {
        switch (fact?.label) {
        case "确认持械": return (root.uiLocale==="zh-Hant"?"確認持械":qsTr("确认持械"))
        case "可能持械": return qsTr("可能持械")
        default: return fact ? factText(fact.label, fact.labelEn) : ""
        }
    }
    function inputMajorEvent() {
        return null // This presentation slot now belongs exclusively to support.
    }
    readonly property var majorEventObj: inputMajorEvent()
    onMajorEventObjChanged: { if (!majorEventObj) holdGeometry(); refreshStatusPresentation() }
    readonly property bool hasAnyStatus: inputStatusVisible(status)

    // --- Derived caption fields (never mutate status!) ---------------------
    property string timedCaptionKey: ""
    property real timedCaptionAt: -1
    function syncCaptionClock() {
        const key = caption ? String(caption.identity || caption.audioId || caption.text || "") : ""
        if (key !== timedCaptionKey) { timedCaptionKey = key; timedCaptionAt = -1 }
        if (!caption) return
        if (caption.updatedAt !== undefined && isFinite(Number(caption.updatedAt)))
            timedCaptionAt = Number(caption.updatedAt)
        else {
            const report = status && status.lastReport
            if (report && caption.audioId && report.asset_id === caption.audioId && isFinite(Number(report.updatedAt)))
                timedCaptionAt = Number(report.updatedAt)
        }
    }
    // Only complete, unambiguous visual-only messages may be collapsed into
    // the status headline. Tactical speech is always retained verbatim.
    function visualOnlyMessage(text) {
        const key = String(text).toLowerCase().replace(/[\s，。！？、；：,.!?;:’']/g, "")
        if (["失去目视","失去目视继续搜索","lostvisual","lostvisualcontinuingthesearch","용의자놓침","용의자놓침수색계속"].indexOf(key) >= 0) return "lost"
        if (["报告目视","恢复目视","已恢复目视","visualconfirmed","visualregained","용의자발견","용의자재발견"].indexOf(key) >= 0) return "visual"
        return ""
    }
    function visualReportText(value, visibleText) {
        const source = value?.sourceText || ""
        // Recognize a known original across languages and keep the legacy
        // shorthand used by packs without a matching source phrase.
        return visualOnlyMessage(source) ? source : visibleText
    }
    readonly property string captionVisualText: visualReportText(caption, captionDisplayPlain)
    readonly property string captionVisualOnly: visualOnlyMessage(captionVisualText)
    readonly property bool captionRedundant: hasAnyStatus && !captionProvisional && visualObj !== null
        && !visualStale && captionVisualOnly !== ""
        && (captionVisualOnly === "lost" ? visualState === "lost"
            && (!/搜索|search|수색/i.test(captionVisualText) || mergeSearch) : isVisualConfirmed)
    readonly property bool captionSuperseded: hasAnyStatus && !captionProvisional && visualObj !== null
        && captionVisualOnly !== "" && timedCaptionAt >= 0
        && timedCaptionAt < Number(visualObj.updatedAt)
        && (captionVisualOnly === "lost" ? isVisualConfirmed : visualState === "lost")
    function captionPlain(value) {
        if (!value) return ""
        const stable = String(value.stableText || ""), draft = String(value.provisionalText || "")
        return stable.length || draft.length ? stable+draft : String(value.text || "")
    }
    function captionKey(value) {
        return value ? JSON.stringify([String(value.identity || value.audioId || captionPlain(value)),
            String(value.audioId || "")]) : ""
    }
    function captionRole(value) {
        const role = value ? String(value.speakerRole || "").trim().toLowerCase() : ""
        if (["dispatcher","dispatch","central_dispatch","中央调度"].indexOf(role) >= 0) return "dispatcher"
        if (["officer","警员"].indexOf(role) >= 0) return "officer"
        return ["air_dispatch", "military", "air_unit"].indexOf(role) >= 0 ? role : ""
    }
    function captionTime(value) {
        if (!value) return -1
        if (value.updatedAt !== undefined && isFinite(Number(value.updatedAt))) return Number(value.updatedAt)
        const report = status && status.lastReport
        if (report && value.audioId && report.asset_id === value.audioId && isFinite(Number(report.updatedAt))) return Number(report.updatedAt)
        return -1
    }
    function captionIsVisible(value) {
        if (!showCaption || !hasVideoArea || !value || value.visible === false || !captionPlain(value).trim()) return false
        // Keep visual confirmation / lost-sight dialogue even when the status card agrees.
        return true
    }
    readonly property bool captionVisible: visibleCaptionInputs.length > 0
    readonly property bool captionProvisional: caption ? caption.provisional === true : false
    readonly property string captionStable: caption && caption.stableText ? String(caption.stableText) : ""
    readonly property string captionDraft:  caption && caption.provisionalText ? String(caption.provisionalText) : ""
    readonly property string captionFallback: caption && caption.text ? String(caption.text) : ""
    readonly property string captionDisplayPlain: (captionStable.length > 0 || captionDraft.length > 0)
                                                  ? (captionStable + captionDraft) : captionFallback
    readonly property string captionSourceText: (caption && caption.sourceText) ? String(caption.sourceText) : ""
    readonly property string captionSpeakerRole: captionRole(caption)
    function speakerLabel(role) {
        const localized = labelLocale && HudLanguage.base(labelLocale) !== "zh"
            ? HudLanguage.text(labelLocale, role || "police") : ""
        if (localized) return localized
        switch (role) {
        case "dispatcher": return (root.uiLocale==="zh-Hant"?"調度中心":qsTr("调度中心"))
        case "officer": return (root.uiLocale==="zh-Hant"?"警員":qsTr("警员"))
        case "air_dispatch": return qsTr("空中支援")
        case "military": return (root.uiLocale==="zh-Hant"?"軍方":qsTr("军方"))
        case "air_unit": return (root.uiLocale==="zh-Hant"?"空中單位":qsTr("空中单位"))
        default: return (root.uiLocale==="zh-Hant"?"警頻":qsTr("警频"))
        }
    }
    readonly property string captionSpeakerLabel: speakerLabel(captionSpeakerRole)
    readonly property bool captionShowEnglish: (showSourceText || caption && caption.showEnglish === true) && captionSourceText.length > 0
    readonly property string captionIdentity: caption ? String(caption.identity || "") + "|" + captionDisplayPlain : ""

    // Formatted rich text: pinned confirmed prefix in crisp ink, trailing draft in calmer ink
    readonly property string captionRichHtml: {
        if (captionProvisional && (captionStable.length > 0 || captionDraft.length > 0)) {
            const p = escapeHtml(captionStable)
            const d = escapeHtml(captionDraft)
            return "<font color=\"" + cInkPrimary + "\">" + p + "</font>"
                 + "<font color=\"" + cInkProvisional + "\">" + d + "</font>"
        }
        if (captionProvisional) {
            return "<font color=\"" + cInkProvisional + "\">" + escapeHtml(captionDisplayPlain) + "</font>"
        }
        return "<font color=\"" + cInkPrimary + "\">" + escapeHtml(captionDisplayPlain) + "</font>"
    }

    // Calm resting opacity when radio is silent (keeps status legible without hogging view)
    readonly property real statusRestingOpacity: captionVisible || supportNotice !== null

                                                 ? 1.0 : 0.88

    // When GameSub is configured at "top" AND actively displaying, relocate the
    // police caption strip just above GTA's native subtitle band (76% H) so it
    // never collides with top-centered GameSub text.
    readonly property bool relocateCaptionAboveNative: !radioPlacement && radioPosition === "topLeft"
        && gameSubActive && gameSubPosition === "top"
    readonly property bool captionOutsideStack: radioPlacement !== null || statusPlacement !== null
        || radioPosition !== statusPosition || relocateCaptionAboveNative
    readonly property rect statusBounds: statusPresence.shown
        ? Qt.rect(videoRect.x + (policeStack.x+(statusWrapper.x+statusCard.x)*policeStack.scale)*hudScale,
                  videoRect.y + (policeStack.y+(statusWrapper.y+statusCard.y)*policeStack.scale)*hudScale,
                  statusCard.width*hudScale*policeStack.scale, statusCard.height*hudScale*policeStack.scale)
        : Qt.rect(0, 0, 0, 0)

    // =======================================================================
    // Video Content Stage (strictly bounded to actual displayed video frame)
    // =======================================================================
    Item {
        id: videoFrame
        x: root.videoRect.x
        y: root.videoRect.y
        width: root.vW
        height: root.vH
        clip: true

        Item {
            id: videoStage
            width: root.designWidth
            height: root.designHeight
            scale: root.hudScale
            transformOrigin: Item.TopLeft
            readonly property real marginX: root.hudLeftMargin
            readonly property real marginY: root.hudTopMargin + (root.hudScale > 0 ? root.topInset/root.hudScale : 0)
            readonly property real captionMaxWidth: root.captionWidthLimit
            function bottomEdge(margin) {
                return Math.min(height-margin, root.hudScale > 0
                    ? (root.height-root.videoRect.y-root.bottomInset)/root.hudScale-marginX : height-margin)
            }
            readonly property real statusBottomEdge: bottomEdge(root.radioAlignRight && root.radioAnchoredBelow
                ? root.hudBottomMargin : root.detachedCardBottomMargin)

            // -------------------------------------------------------------------
            // Corner stack: top-left grows down; bottom-right grows up.
            // -------------------------------------------------------------------
            Item {
                id: policeStack
                opacity: root.cardAlpha
                visible: opacity>0
                Rectangle { anchors.fill:parent; visible:root.editFocus===1; color:"transparent"; border.color:"#ffa8d1"; border.width:2;z:999 }
                objectName: "policeStatusPlacement"
                x: root.statusPlacement ? Math.max(0, Math.min(root.statusPlacement.x*videoStage.width,videoStage.width-width*scale))
                    : root.bottomRight ? videoStage.width-videoStage.marginX-width : videoStage.marginX
                y: root.statusPlacement ? Math.max(0, Math.min(root.statusPlacement.y*videoStage.height,videoStage.height-height*scale))
                    : root.bottomRight ? videoStage.statusBottomEdge-height : videoStage.marginY
                scale: root.statusPlacement ? root.statusPlacement.scale : 1
                transformOrigin: Item.TopLeft
                width: Math.max(statusWrapper.width,majorEventWrapper.width,topCaptionHost.width)
                height: statusSlot.height+majorEventWrapper.height+topCaptionHost.height

                // ===============================================================
                // 1. STATUS INDICATOR CAPSULE (Confirmed Facts Only)
                // ===============================================================
                Item {
                    id: statusSlot
                    x: root.bottomRight ? policeStack.width-width : 0
                    y: root.bottomRight ? topCaptionHost.height+majorEventWrapper.height : 0
                    width: statusWrapper.width
                    height: statusSlotH.value
                    DampedScalar {
                        id: statusSlotH
                        target: statusPresence.shown ? statusWrapper.height : 0
                        deferred: false
                        settleHidden: statusPresence.shown && statusPresence.progress > 0
                            || ((!captionBoxTop.shown || root.captionOutsideStack || captionBoxTop.entering)
                                && (!majorPresence.shown || majorPresence.entering))
                    }
                }
                Item {
                    id: statusWrapper
                    // Avoid reallocating a supersampled texture on every spring step.
                    layer.enabled: false
                    objectName: "policeStatusCard"
                    x: statusSlot.x
                    y: statusSlot.y + (root.bottomRight ? statusSlot.height-height : 0)
                    width: Math.min(root.nativeMinimapWidth,cardW.value)
                    height: cardH.value
                    visible: statusPresence.shown
                    property bool entryLayoutReady: true
                    opacity: entryLayoutReady ? 1 : 0
                    // The native window can have been hidden. Let its first
                    // layout polish finish before measuring the seed's centre.
                    Timer {
                        id: statusEntryMeasure
                        interval: root.reducedMotion ? 0 : 32
                        onTriggered: {
                            root.arrangeStatusContent()
                            cardW.snap(); cardH.snap()
                            statusWrapper.entryLayoutReady = true
                        }
                    }
                    SidePresence {
                        id: statusPresence
                        revealReady: statusWrapper.entryLayoutReady && statusSlot.height+0.5 >= statusWrapper.height
                        onPreparingEntry: {
                            statusWrapper.entryLayoutReady = false
                            cardW.snap(); cardH.snap()
                            statusEntryMeasure.restart()
                        }
                        onRetired: {
                            if (!root.status) {
                                root.displayedStatusSignature = ""
                                root.displayedStatus = null
                                root.factRevisions = ({}); root.textColors = ({})
                            } else if (root.showStatus && !root.inputStatusVisible(root.status)) {
                                root.displayedStatusSignature = ""
                                root.displayedStatus = null
                            }
                        }
                    }

                    Rectangle {
                        id: statusCard
                        objectName: "policeStatusPanel"
                        // Veyra native D3D12 video-cutout integration (passive = never eats clicks)
                        readonly property bool videoCover: statusWrapper.visible && statusWrapper.opacity > 0.01
                        readonly property bool passiveVideoCover: true
                        readonly property real coverRadius: radius

                        readonly property int leftPadding: root.statusHorizontalPadding
                        readonly property int rightPadding: root.statusHorizontalPadding
                        readonly property real targetWidth: root.desiredStatusWidth
                        readonly property real targetHeight: root.hasAnyStatus || statusPresence.shown
                            ? Math.min(root.statusHeightLimit, Math.ceil(statusContent.implicitHeight+18)) : 0
                        readonly property real shownWidth: cardW.value
                        readonly property bool widthAnimating: cardW.animating
                        x: root.statusAlignRight ? statusWrapper.width-width : 0
                        y: (statusWrapper.height-height)/2
                        width: root.revealWidth(statusWrapper.width,statusPresence.progress)
                        height: root.revealHeight(statusWrapper.height,statusPresence.progress)
                        DampedScalar { id: cardW; objectName: "policeCardWidthMotion"; target: statusCard.targetWidth; deferred: root.geometryHolding && target < value; settleHidden: !statusPresence.shown || statusPresence.progress === 0 }
                        DampedScalar { id: cardH; omega: target > value ? 24 : 28; objectName: "policeCardHeightMotion"; target: statusCard.targetHeight; deferred: root.geometryHolding && target < value; settleHidden: !statusPresence.shown || statusPresence.progress === 0 }
                        radius: root.statusCornerRadius
                        color: Qt.rgba(.035,.07,.14,root.cardBackground)
                        border.width: 0
                        clip: true

                        Column {
                            id: statusContent
                            objectName: "policeStatusContent"
                            opacity: root.statusRestingOpacity
                            x: statusCard.leftPadding-statusCard.x
                            y: root.statusMirrored ? statusCard.height-height-9 : 9
                            readonly property real targetInnerWidth: Math.max(0,statusCard.targetWidth-statusCard.leftPadding-statusCard.rightPadding)
                            width: targetInnerWidth
                            spacing: 0
                            Behavior on opacity { NumberAnimation { duration: root.dur(root.animEnterMs) } }

                            Column {
                                id: statusBody; objectName: "b3Body"
                                readonly property int phase15: Number((root.displayedStatus || {}).phase15 || 0)
                                width: parent.width
                                spacing: 7
                                readonly property bool tw: root.uiLocale === "zh-Hant"
                                readonly property bool ended: root.isStandDown && (!root.isVisualConfirmed ||
                                    Number((root.displayedStatus.action || root.searchObj || {}).updatedAt || 0) >= Number(root.visualObj.updatedAt || 0))
                                readonly property bool seen: root.isVisualConfirmed && !ended
                                readonly property bool tracked: !!(root.displayedStatus && root.displayedStatus.tracked) && !ended
                                readonly property bool pursuing: tracked && !!root.displayedStatus.pursuit
                                readonly property bool paired: !!(root.displayedStatus && root.displayedStatus.paired)
                                readonly property var people: {
                                    const rows=root.appearanceColumns.slice(0,2)
                                    if (phase15 && paired) {
                                        while (rows.length<2) rows.push({subjectId:rows.length?"suspect_b":"suspect_a",description:"",marking:"",rows:[]})
                                    }
                                    return rows
                                }
                                readonly property var teams: root.deploymentItems.filter(v=>root.supportGroup(v)<3)
                                readonly property var road: root.deploymentItems.find(v=>root.supportGroup(v)===3) || null
                                readonly property color dim: "#b8c4d8"
                                readonly property color hot: "#ff727a"
                                Item {
                                    width: parent.width
                                    height: 31
                                    Rectangle {
                                        width: 10; height: 10; radius: 5; x: 2; y: 11
                                        color: (statusBody.seen || statusBody.pursuing) ? statusBody.hot : statusBody.dim
                                        opacity: statusBody.seen && wave.tick ? .8+.2*Math.cos(wave.phase*12.566) : 1
                                    }
                                    BText {
                                        id: title14
                                        x: 22; height: parent.height; font.pixelSize: 21; font.bold: true
                                        text: statusBody.phase15===4 ? (statusBody.tw?"區域警戒":"区域警戒") : statusBody.phase15===1 ? (statusBody.tw?"已報案":"已报案") : statusBody.ended ? "解除追捕" : (statusBody.seen || statusBody.pursuing) ? "追捕中" : statusBody.tracked ? (statusBody.tw?"追蹤中":"追踪中") : "搜索中"
                                    }
                                    BText {
                                        x: title14.x+title14.width+10; height: parent.height
                                        color: (statusBody.seen || statusBody.pursuing) ? statusBody.hot : statusBody.dim
                                        text: statusBody.phase15===4 ? (root.recognitionMask ? (statusBody.tw?"線索吻合":"线索吻合") : (statusBody.tw?"未確認身分":"未确认身份")) : statusBody.phase15===1 ? (statusBody.tw?"待確認":"待确认") : statusBody.ended ? "" : statusBody.seen ? (root.visualState==="regained" ? (statusBody.tw?"再次發現":"再次发现") : (statusBody.tw?"已被發現":"已被发现"))
                                            : statusBody.pursuing ? (statusBody.tw?"警方追蹤":"警方追踪") : root.isVisualLost ? (statusBody.tw?"失去目視":"失去目视") : (!root.visualStale && (root.visualState==="reported" || root.visualState==="suspected") ? root.visualStateLabel : (statusBody.tw?"目視未確認":"目视未确认"))
                                    }
                                    BText {
                                        anchors.right: parent.right; height: parent.height; color: statusBody.dim; font.pixelSize: 13
                                        readonly property real latest: root.latestStatusUpdate(root.displayedStatus)
                                        objectName: "phaseClock15"
                                        text: {
                                            const state=root.displayedStatus || {}
                                            if (state.phase15===3 || state.phase15===6) {
                                                const n=Number(state.seenSec15)
                                                if (!(n>=0)) return ""
                                                if (!n) return statusBody.tw?"剛剛":"刚刚"
                                                return n>=60 ? Math.floor(n/60)+(statusBody.tw?"分鐘前":"分钟前") : n+"秒前"
                                            }
                                            if (state.phase15===5) return ""; return state.phase15 ? root.formatAge(state.entered15,false) : (latest>=0 ? root.formatAge(latest,false) : "")
                                        }
                                    }
                                }
                                Rectangle { width: parent.width; height: 1; color: "#435369" }
                                Row {
                                    width: parent.width; spacing: 7
                                    Repeater {
                                        model: 3
                                        Rectangle {
                                            required property int index
                                            width: (statusBody.width-14)/3; height: 31; radius: 6
                                            color: "#aa202f46"; border.color: "#39465b"
                                            Row {
                                                anchors.centerIn: parent; spacing: 7
                                                SignalGlyph { width: 18; height: 18; y: 3; kind: index; known: !!(root.recognitionMask & (1<<index)) }
                                                BText { height: 24; text: ["外貌",statusBody.tw?"衣著":"衣着",statusBody.tw?"載具":"载具"][index] }
                                            }
                                        }
                                    }
                                }
                                Repeater {
                                    model: 2
                                    Item {
                                        required property int index
                                        width: statusBody.width; height: 22
                                        readonly property var fact: index ? root.mobilityObj : root.locationObj
                                        readonly property bool foot: !!(index && fact && ["foot","swimming"].includes(fact.mode))
                                        SignalGlyph { x: 1; y: 2; width: 18; height: 18; kind: index ? (parent.foot?0:2) : 3; known: !!parent.fact }
                                        BText {
                                            x: 28; height: 22; color: statusBody.dim; font.weight: Font.Normal
                                            text: index ? (parent.foot ? (statusBody.tw?"移動方式":"移动方式") : (statusBody.tw?"目標載具":"目标载具")) : (parent.fact && parent.fact.kind==="lastTracked" ? ((statusBody.phase15===3 || statusBody.phase15===6) ? (statusBody.tw?"最後目擊":"最后目击") : "最后追踪") : parent.fact && parent.fact.kind==="incident" ? (statusBody.phase15===2 ? (statusBody.tw?"目擊位置":"目击位置") : (statusBody.phase15===3 || statusBody.phase15===6) ? (statusBody.tw?"最後目擊":"最后目击") : "案件位置") : parent.fact && parent.fact.kind==="deployment" ? (statusBody.tw?"部署地點":"部署地点") : statusBody.phase15===1 ? "案件位置" : statusBody.phase15===2 ? (statusBody.tw?"目擊位置":"目击位置") : (statusBody.phase15===3 || statusBody.phase15===6) ? (statusBody.tw?"最後目擊":"最后目击") : "已知位置")
                                        }
                                        BText {
                                            objectName: "factValue"+index
                                            fontSizeMode: Text.HorizontalFit; minimumPixelSize: 12
                                            x: 104; width: parent.width-x; height: 22; font.pixelSize: 16
                                            textFormat: Text.StyledText
                                            text: {
                                                if (!parent.fact) return index && root.vehicleKnown ? root.mobilityLabel : "未知"
                                                let s=String(index ? root.mobilityLabel : root.locationText(parent.fact)).replace(/&/g,"&amp;").replace(/</g,"&lt;")
                                                let m=index && s.match(/^([^色]{1,4}色)/)
                                                if (!m) return s
                                                let c=root.vehiclePaint[parent.fact.colorKey] || (m[1].includes("青") ? "#63e4d5" : root.cardInkColor)
                                                return '<font color="'+c+'">'+m[1]+'</font>'+s.slice(m[1].length)
                                            }
                                        }
                                    }
                                }
                                Rectangle { width: parent.width; height: 1; color: "#435369"; visible: details.visible }
                                Item {
                                    id: details
                                    visible: !!(statusBody.paired || statusBody.people.length || root.suspectsObj || root.threatObj || root.trackerObj)
                                    width: parent.width; height: 22
                                    BText {
                                        height: 22; font.pixelSize: 16
                                        text: (statusBody.paired || statusBody.people.length===2) ? (statusBody.tw?"兩名嫌犯":"两名嫌犯") : (root.suspectsObj || {}).label || (statusBody.people.length ? (statusBody.phase15 ? (statusBody.tw?"嫌犯資訊":"嫌犯信息") : "一名嫌犯"):"")
                                    }
                                    BText {
                                        height: 22; anchors.right: parent.right; color: statusBody.hot
                                        text: (root.threatObj || {}).label || (root.trackerObj || {}).label || ""
                                    }
                                }
                                Row {
                                    width: parent.width; spacing: 8; visible: statusBody.people.length>0
                                    Repeater {
                                        model: statusBody.people.length
                                        Rectangle {
                                            id: personTile
                                            required property int index
                                            readonly property var p: statusBody.people[index] || {rows:[]}
                                            readonly property bool solo: statusBody.people.length===1
                                            readonly property string portrait: root.appearanceText(p)
                                            readonly property var features: portrait.split(" · ")
                                            readonly property bool covered: p.rows.some(r=>r.part==="headgear")
                                            function hairTrait(t) {
                                                return /(?:头发|頭髮|发|髮|光头|光頭|马尾|馬尾|辫子|辮子|寸头|寸頭|平头|平頭)$/.test(t)
                                            }
                                            readonly property string hair: covered ? "" : features.filter(t=>hairTrait(t)).join(" · ")
                                            readonly property string who: (hair ? features.filter(t=>!hairTrait(t)).join(" · ") : portrait) || (hair ? "嫌犯" : "外貌未知")
                                            readonly property int inset: solo ? 46 : 34
                                            width: solo ? statusBody.width : (statusBody.width-8)/2
                                            height: solo ? 62 : 106; radius: 8; color: "#cf1c2b42"
                                            Rectangle {
                                                x: 9; y: personTile.solo ? 17 : 9
                                                width: personTile.solo ? 28 : 19; height: width; radius: width/2
                                                color: root.appearanceText(personTile.p) ? statusBody.hot : "#69798e"
                                                Image {
                                                    anchors.fill: parent; sourceSize: Qt.size(64,64)
                                                    source: "data:image/svg+xml,"+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="white" d="'+(personTile.who.includes("女")?"M6 14Q5 3 12 3T18 14L14 15Q20 16 20 20H4Q4 16 10 15Z":"M7 9a5 6 0 1 0 10 0a5 6 0 1 0 -10 0M4 20Q4 15 12 15T20 20Z")+'"/></svg>')
                                                }
                                            }
                                            BText {
                                                x: personTile.inset; y: 6; height: 24; width: parent.width-x-6
                                                objectName: "identity151_"+personTile.index
                                                text: personTile.who
                                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11
                                            }
                                            Repeater {
                                                model: 3
                                                Item {
                                                    required property int index
                                                    readonly property var garment: personTile.p.rows.find(r=>r.part===["headgear","top","bottom"][index] || index===1 && r.part==="fullBody")
                                                    width: (personTile.width-personTile.inset-6)/(personTile.solo?3:1)
                                                    height: 24; x: personTile.inset+(personTile.solo?index*width:0); y: 31+(personTile.solo?0:index*23)
                                                    Rectangle { visible: personTile.solo && index>0; width: 1; height: 14; y: 5; color: "#738299" }
                                                    BText {
                                                        width: parent.width; height: parent.height; font.pixelSize: 14
                                                        horizontalAlignment: !personTile.solo || !index ? Text.AlignLeft : index===1 ? Text.AlignHCenter : Text.AlignRight
                                                        objectName: "clue151_"+personTile.index+"_"+parent.index
                                                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11
                                                        readonly property string rawLabel: !parent.index && personTile.hair ? personTile.hair : parent.garment ? [(parent.garment.colorLabel===parent.garment.colorKey || String(parent.garment.description).startsWith(parent.garment.colorLabel)) ? "" : parent.garment.colorLabel,parent.garment.description].filter(Boolean).join("").replace(/ · /g,"") : ""
                                                        textFormat: Text.StyledText
                                                        color: rawLabel ? root.cardInkColor : statusBody.dim
                                                        text: {
                                                            if (!rawLabel.trim()) return root.cardLocale==="en" ? "Unknown" : "未知"
                                                            const label=rawLabel.replace(/&/g,"&amp;").replace(/</g,"&lt;")
                                                            const prefix=label.match(/^([深浅淺亮]?[黑灰白银銀蓝藍绿綠红紅橙黄黃金棕米粉紫]色)/)
                                                            if (!prefix) return label
                                                            const hue=parent.garment ? root.vehiclePaint[parent.garment.colorKey] : root.vehiclePaint[({"黑":"black","灰":"grey","白":"white","银":"silver","銀":"silver","棕":"brown","金":"gold","红":"red","紅":"red","蓝":"blue","藍":"blue","紫":"purple","粉":"pink","绿":"green","綠":"green"})[prefix[1].slice(-2,-1)]]
                                                            return hue ? '<font color="'+hue+'">'+prefix[1]+'</font>'+label.slice(prefix[1].length) : label
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                Row {
                                    width: parent.width; spacing: 6; visible: statusBody.teams.length>0
                                    Repeater {
                                        model: statusBody.teams.length
                                        Rectangle {
                                            required property int index
                                            readonly property var team: statusBody.teams[index]
                                            readonly property int group: team ? root.supportGroup(team) : 0
                                            width: (statusBody.width+6)/Math.max(1,statusBody.teams.length)-6
                                            height: 28; radius: 6; border.color: ["#69bcff","#79eb9d","#ffb858"][group]
                                            color: Qt.rgba(border.color.r,border.color.g,border.color.b,.12)
                                            SignalGlyph { x: Math.max(5,(parent.width-teamText.contentWidth-22)/2); y: 6; width: 16; height: 16; kind: parent.group+5 }
                                            BText {
                                                id: teamText; x: 23; width: parent.width-26; height: 28; horizontalAlignment: Text.AlignHCenter
                                                color: parent.border.color; font.pixelSize: 13; minimumPixelSize: 10; fontSizeMode: Text.HorizontalFit
                                                text: parent.team ? root.stageLabel(parent.team).replace("军方增援","军方").replace("軍方增援","軍方") : ""
                                            }
                                        }
                                    }
                                }
                                Rectangle {
                                    visible: !!statusBody.road; width: parent.width; height: 22; radius: 4; color: "#101623"; clip: true
                                    Row {
                                        x: -20+20*(wave.phase*4%1)
                                        Repeater {
                                            model: statusBody.road ? Math.ceil(statusBody.width/20)+2 : 0
                                            Item { width: 20; height: 22
                                                Rectangle { x: 5; y: -6; width: 9; height: 34; rotation: 30; color: "#ffda41" }
                                            }
                                        }
                                    }
                                    Rectangle {
                                        anchors.centerIn: parent; height: 22; width: roadText.width+40; color: "#101623"
                                        SignalGlyph { x: 8; y: 3; width: 16; height: 16; kind: 8 }
                                        BText { id: roadText; x: 29; height: 22; font.pixelSize: 13; color: "#ffda41"; text: statusBody.road ? root.stageLabel(statusBody.road) : "" }
                                    }
                                }
                            }
                        }
                    }
                    Item {
                        id: wave; objectName: "b3Wave"
                        anchors.fill: statusCard; z: 4
                        property real phase: 0
                        property real power: (statusBody.seen || statusBody.pursuing) ? 1 : 0
                        Behavior on power { NumberAnimation { duration: root.reducedMotion ? 0 : (statusBody.seen ? 360 : 600); easing.type: Easing.InOutSine } }
                        readonly property bool tick: visible && statusWrapper.opacity > 0 && statusPresence.shown && !root.reducedMotion && (power>0 || !!statusBody.road)
                        Timer {
                            objectName: "waveTimer"; running: wave.tick; interval: 34; repeat: true
                            onTriggered: {
                                wave.phase=(wave.phase+interval/2400)%1
                                if (wave.power>0) wave.beat=(wave.beat+interval/1380)%1
                            }
                        }
                        Rectangle {
                            anchors.fill: parent; color: "transparent"; radius: statusCard.radius
                            readonly property real mix: wave.power
                            border.color: Qt.rgba(.56,.63,.73,.92-.26*mix)
                            border.width: 1.5; antialiasing: true
                        }

                        // C: one shared pulse, four cached corner images. No per-frame blur.
                        property real beat: 0
                        readonly property real pulse: root.reducedMotion ? 0 : Math.cos(beat*2*Math.PI)
                        readonly property string blue: "data:image/png;base64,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"
                        readonly property string red: "data:image/png;base64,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"
                        Repeater {
                            model: 4
                            Image {
                                required property int index
                                objectName: "corner152_"+index
                                readonly property bool rightSide: index%2===1
                                readonly property bool bottomSide: index>=2
                                width: 90; height: 72
                                x: rightSide ? wave.width-width+16 : -16
                                y: bottomSide ? wave.height-height+16 : -16
                                source: rightSide ? wave.red : wave.blue
                                mirror: rightSide
                                mirrorVertically: bottomSide
                                smooth: true
                                visible: wave.power>0 && wave.width>=148 && wave.height>=112
                                opacity: wave.power*(.61+(rightSide ? .39 : -.39)*wave.pulse)
                            }
                        }
                    }

                }

                // ===============================================================
                // 2. TRANSIENT MAJOR-EVENT BANNER (Auto-clears, never squats HUD)
                // ===============================================================
                Item {
                    id: majorEventWrapper
                    objectName: "policeMajorEvent"
                    x: root.bottomRight ? policeStack.width-width : 0
                    y: root.bottomRight ? topCaptionHost.height : statusSlot.height
                    width: statusWrapper.width
                    height: majorH.value
                    visible: height > 0 || majorPresence.shown
                    SidePresence { id: majorPresence; revealReady: majorEventWrapper.height+0.5 >= majorEventCard.nominalHeight+8 }
                    DampedScalar {
                        id: majorH
                        target: majorPresence.shown || root.supportTransitionActive ? majorEventCard.nominalHeight+8 : 0
                        deferred: root.geometryHolding && target < value
                        settleHidden: (!statusPresence.shown || statusPresence.entering)
                            && (!captionBoxTop.shown || root.captionOutsideStack || captionBoxTop.entering)
                    }

                    Rectangle {
                        id: majorEventCard
                        objectName: "policeSupportNoticeFrame"
                        readonly property bool videoCover: majorEventWrapper.visible && majorEventWrapper.opacity > 0.01
                        readonly property bool passiveVideoCover: true
                        readonly property real coverRadius: radius

                        // One progress drives the notice exit and the incoming chip.
                        readonly property real revealProgress: root.supportTransitionActive
                            ? 1-root.supportTransitionProgress : majorPresence.progress
                        readonly property bool isRadioReport: majorPresence.content !== null && majorPresence.content.kind === "radio_report"
                        readonly property bool isCritical: false
                        readonly property real remainFrac: majorPresence.content !== null
                            ? Math.max(0, Math.min(1, 1 - root.ageSec(majorPresence.content.updatedAt) / Math.max(1, 2)))
                            : 0

                        readonly property real nominalHeight: Math.ceil(majorRow.implicitHeight + 12)
                        x: root.statusAlignRight ? majorEventWrapper.width-width : 0
                        y: (root.bottomRight ? 0 : 8)+(nominalHeight-height)/2
                        visible: majorPresence.shown
                        width: root.revealWidth(majorEventWrapper.width,majorEventCard.revealProgress)
                        height: root.revealHeight(nominalHeight,majorEventCard.revealProgress)
                        radius: root.radiusPanel
                        // v1.1 v2: one flat plate for every notice; risk lives in the label colour.
                        color: root.cPlateBg
                        border.width: root.cardBackground > 0 ? 1 : 0
                        border.color: isCritical ? root.wantedRed : isRadioReport ? root.cPlateStroke : root.cPlateStroke
                        clip: true

                        RowLayout {
                            id: majorRow
                            layer.enabled: false
                            layer.smooth: true
                            layer.textureSize: root.panelTexture(width, height, root.statusPlacement)
                            layoutDirection: root.statusMirrored ? Qt.RightToLeft : Qt.LeftToRight
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: root.statusHorizontalPadding
                            width: Math.max(0,majorEventWrapper.width-2*root.statusHorizontalPadding)
                            spacing: 8

                            // The notice shows the same filled label the support row will hold.
                            Rectangle {
                                objectName: "policeSupportNoticeLabel"
                                Layout.alignment: Qt.AlignVCenter
                                Layout.maximumWidth: majorRow.width
                                implicitWidth: Math.ceil(noticeLabel.implicitWidth) + 31
                                implicitHeight: root.supportChipHeight
                                radius: 3
                                color: majorPresence.content ? root.stageTone(majorPresence.content.stage,majorPresence.content.unit,majorPresence.content.direction) : "transparent"
                                RowLayout {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width-10, Math.ceil(noticeLabel.implicitWidth)+21)
                                    spacing: 4
                                    ClueIcon {
                                        Layout.alignment: Qt.AlignVCenter
                                        Layout.preferredWidth: root.clueIconSize
                                        Layout.preferredHeight: root.clueIconSize
                                        name: majorPresence.content ? root.stageIconName(majorPresence.content.stage,majorPresence.content.unit,majorPresence.content.direction) + "-glyph" : "stage-pending-glyph"
                                    }
                                    CardRowText {
                                        id: noticeLabel
                                        Layout.alignment: Qt.AlignVCenter
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        text: majorPresence.content ? root.stageLabel(majorPresence.content) : ""
                                        color: "#FFFFFF"
                                        font.pixelSize: root.pxSupport
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }

                            CardText {
                                visible: true
                                text: majorPresence.content && root.unitKey(majorPresence.content) === "roadblock"
                                    ? root.message("roadblock", qsTr("路障")) : root.message("support", qsTr("支援"))
                                color: majorEventCard.isCritical ? root.cInkSecondary : root.cInkSecondary
                                font.pixelSize: root.pxMeta
                            }
                        }

                        // Calm draining bar (visual cue that this alert is temporary, zero flash)
                        Rectangle {
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            height: 2
                            width: parent.width * majorEventCard.remainFrac
                            color: majorPresence.content ? root.stageTone(majorPresence.content.stage,majorPresence.content.unit,majorPresence.content.direction) : root.cInkSecondary
                            opacity: 0.85
                        }
                    }
                }

                // ===============================================================
                // 3. POLICE RADIO CAPTION STRIP (Above status at bottom-right)
                //    Left-aligned + width-stabilized for tentative fingerprint candidates.
                // ===============================================================
                Item {
                    id: topCaptionHost
                    objectName: "policeCaptionHost"
                    x: root.bottomRight ? policeStack.width-width : 0
                    y: root.bottomRight ? 0 : statusSlot.height+majorEventWrapper.height
                    visible: !root.captionOutsideStack
                    DampedScalar { id: captionGap; target: statusPresence.shown || majorPresence.shown ? 8 : 0 }
                    width: root.captionOutsideStack ? 0 : captionBoxTop.width
                    height: !root.captionOutsideStack && captionBoxTop.shown ? captionBoxTop.height+captionGap.value : 0
                }
            }

            // Keep the same instances when top entertainment subtitles
            // move the police stack above the native dialogue band.
            PoliceCaptionStack {
                id: captionBoxTop
                opacity: root.radioAlpha
                visible: shown && opacity>0
                Rectangle { anchors.fill:parent; visible:root.editFocus===2; color:"transparent"; border.color:"#ffa8d1"; border.width:2;z:999 }
                objectName: root.radioPlacement ? "customPoliceRadio"
                    : root.relocateCaptionAboveNative ? "policeFallbackCaption" : "policeCaptionStack"
                active: root.captionVisible
                x: root.radioPlacement ? Math.max(0, Math.min(root.radioPlacement.x*videoStage.width,videoStage.width-width*scale))
                    : !root.captionOutsideStack ? policeStack.x+topCaptionHost.x
                    : root.radioAlignRight ? videoStage.width-videoStage.marginX-width : videoStage.marginX
                y: {
                    if (root.radioPlacement) return Math.max(0, Math.min(root.radioPlacement.y*videoStage.height,videoStage.height-height*scale))
                        + (root.radioAnchoredBelow ? (fullHeight-height)*scale : 0)
                    if (!root.captionOutsideStack)
                        return policeStack.y+topCaptionHost.y+(root.bottomRight ? 0 : captionGap.value)
                    if (root.relocateCaptionAboveNative)
                        return videoStage.height-Math.round(Math.max(videoStage.height * 0.255,
                            (root.hudScale > 0 ? root.bottomInset/root.hudScale : 0) + 20))-height
                    if (root.radioPosition === "aboveMinimap") return videoStage.bottomEdge(root.aboveMinimapMargin)-height
                    if (root.radioPosition === "bottomRight") return videoStage.bottomEdge(root.hudBottomMargin)-height
                    if (root.radioPosition === "belowWanted") return Math.max(videoStage.marginY,root.belowWantedOffset)
                    return videoStage.marginY
                }
                scale: root.radioPlacement ? root.radioPlacement.scale : 1
                transformOrigin: Item.TopLeft
                minWidth: root.captionMinWidth
                maxWidth: videoStage.captionMaxWidth
            }
        }
    }

    // =======================================================================
    // Reusable internal Police Radio Caption Plate (anti-jitter left-aligned)
    // =======================================================================
    component PoliceCaptionStack: Item {
        id: group
        property bool active: false
        property real minWidth: root.captionMinWidth
        property real maxWidth: root.captionWidthLimit
        property bool ready: false
        property var ordered: []
        property string newestKey: ""
        readonly property var slots: [first, second, third]
        readonly property bool shown: slots.some(slot => slot.shown)
        readonly property bool entering: slots.every(slot => !slot.shown || slot.entering)
        width: Math.max(minWidth, ...slots.map(slot => slot.shown ? slot.width : 0))
        height: {
            const shownSlots = ordered.filter(slot => slot.shown)
            return shownSlots.reduce((height, slot, i) =>
                height + slot.rowSpace + (i < shownSlots.length-1 ? slot.rowGap : 0), 0)
        }
        readonly property real fullHeight: {
            const live = ordered.filter(slot => slot.shown)
            return live.reduce((sum,slot,i) => sum+slot.height+(i < live.length-1 ? root.radioRowGap : 0),0)
        }
        visible: shown
        function rowY(slot) {
            let y = 0
            for (const previous of ordered) {
                if (previous === slot) break
                y += previous.rowSpace + previous.rowGap
            }
            return y
        }
        function sync() {
            if (!ready) return
            // AFTER v4: BottomToTop. Input is newest first; the newest line sits at the bottom.
            const incoming = active ? root.visibleCaptionInputs.slice().reverse() : []
            const keys = incoming.map(value => root.captionKey(value))
            newestKey = keys.length ? keys[keys.length-1] : ""
            if (incoming.length===1 && ordered.length===1 && ordered[0].inputCaption && ordered[0].shown) {
                ordered[0].assignedKey = keys[0]
                ordered[0].inputCaption = incoming[0]
                return
            }
            for (const slot of slots) {
                const index = keys.indexOf(slot.assignedKey)
                slot.inputCaption = index < 0 ? null : incoming[index]
                if (index < 0 && !slot.shown) slot.assignedKey = ""
            }
            const next = []
            for (let i=0; i<keys.length; ++i) {
                let slot = slots.find(slot => slot.assignedKey === keys[i])
                if (!slot) {
                    slot = slots.find(slot => !slot.shown && !slot.assignedKey)
                    if (!slot) {
                        // Three physical rows: make room immediately on overflow.
                        // A survivor keeps its own plate and ticker.
                        slot = ordered.slice().reverse().find(slot => !slot.inputCaption)
                        slot.drop()
                    }
                    slot.assignedKey = keys[i]
                    slot.inputCaption = incoming[i]
                }
                next.push(slot)
            }
            // Hold a retiring row in place while it retracts. Its remaining
            // height drives the movement of its neighbours without overlap.
            for (let i=0; i<ordered.length; ++i) {
                const slot = ordered[i]
                if (slot.shown && !slot.inputCaption) next.splice(Math.min(i,next.length),0,slot)
            }
            ordered = next
        }
        property Timer syncLater: Timer { interval:0; onTriggered:group.sync() }
        onActiveChanged: group.syncLater.restart()
        Connections { target: root; function onVisibleCaptionInputsChanged() { group.syncLater.restart() } }
        Component.onCompleted: { ready=true; group.syncLater.restart() }
        StackPlate { id: first; stack: group }
        StackPlate { id: second; stack: group }
        StackPlate { id: third; stack: group }
    }

    component StackPlate: PoliceCaptionPlate {
        id: row
        required property PoliceCaptionStack stack
        x: root.radioAlignRight ? stack.width-width : 0
        y: stack.rowY(row) + (root.radioAnchoredBelow ? rowSpace-height : 0)
        active: inputCaption !== null
        minWidth: stack.minWidth
        maxWidth: stack.maxWidth
        // Previous lines (not the newest) dim the whole plate to 0.5.
        opacity: assignedKey && assignedKey !== stack.newestKey ? 0.5 : 1
        Behavior on opacity { NumberAnimation { duration: root.dur(160) } }
    }

    component PoliceCaptionPlate: Item {
        id: plate
        objectName: "policeCaptionPlate"
        property bool active: false
        property var inputCaption: null
        property string assignedKey: ""
        property real minWidth: root.captionMinWidth
        property real maxWidth: root.captionWidthLimit
        property bool ready: false
        property var presented: ({text:"", role:"", label:"", sourceText:"", showEnglish:false, provisional:false, richHtml:"", key:""})
        property var pending: null
        property string switchPhase: "idle"
        property bool roleSwitch: false
        property real fadeStartedAt: 0
        property int enterMs: 140
        property real bodyLevel: 1
        property real bodyShiftX: 0
        property real badgeLevel: 1
        property real channelPulse: 0
        property real iconPulse: 0
        readonly property bool shown: platePresence.shown
        readonly property bool entering: platePresence.entering
        readonly property real visibilityLevel: platePresence.progress
        readonly property real rowSpace: shown ? root.revealHeight(height,visibilityLevel) : 0
        readonly property real rowGap: shown ? root.radioRowGap*Math.min(1,visibilityLevel/0.36) : 0
        function drop() {
            inputCaption = null
            assignedKey = ""
            platePresence.dismiss()
        }
        SidePresence {
            id: platePresence
            active: plate.active
            onRetired: plate.clearPresentation()
        }
        property real layoutWidth: minWidth
        property real frameWidth: minWidth
        property real frameHeight: 32
        property real frameWidthTarget: minWidth
        property real frameHeightTarget: 32
        property bool instantSize: true
        readonly property string badgeText: presented.text ? root.speakerLabel(presented.role) : ""
        property Timer fitWidthLater: Timer { interval:0; onTriggered:plate.fitWidth() }
        onBadgeTextChanged: plate.fitWidthLater.restart()
        Connections {
            target: root
            function onRadioSizeIndexChanged() { plate.fitWidthLater.restart() }
        }
        readonly property int horizontalPadding: 18
        readonly property int inlineGap: 26
        function speakerWidth(label) { return label ? Math.ceil(speakerMetrics.advanceWidth(label)*root.radioTextScale(root.pxCaption)) + root.radioIconSize + 6 : 0 }
        property real badgeReserve: speakerWidth(badgeText)
        Behavior on badgeReserve {
            enabled: plate.ready && plate.shown && !root.reducedMotion && !plate.instantSize
            NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
        }
        readonly property color channelInk: presented.role === "dispatcher" ? "#ffcf87"
            : presented.role === "military" ? "#AFC49B"
            : presented.role === "air_dispatch" || presented.role === "air_unit" ? "#72e2d8"
            : "#88c4ff"
        FontMetrics { id: speakerMetrics; font.family: root.labelFont; font.pixelSize: root.pxCaption; font.weight: root.speakerWeight }
        ToneTransition { id: channelTone; targetColor: plate.channelInk; durationMs: 260 }

        function snapshot() {
            const c = inputCaption || {}, text = root.captionPlain(c), role = root.captionRole(c)
            const provisional = c.provisional === true
            let richHtml = root.escapeHtml(text)
            if (provisional) richHtml = c.stableText || c.provisionalText
                ? "<font color=\""+root.primaryCaptionInk(text)+"\">"+root.escapeHtml(c.stableText || "")+"</font><font color=\""+root.cInkProvisional+"\">"+root.escapeHtml(c.provisionalText || "")+"</font>"
                : "<font color=\""+root.cInkProvisional+"\">"+root.escapeHtml(text)+"</font>"
            const value = {text:text,role:role,sourceText:String(c.sourceText || ""),
                showEnglish:(root.showSourceText || c.showEnglish === true) && !!c.sourceText,
                provisional:provisional,richHtml:richHtml,identity:root.captionKey(c)}
            value.key = JSON.stringify([value.identity,text,role,value.sourceText,value.showEnglish,provisional])
            return value
        }
        function singleLine(text) {
            return String(text || "").replace(/[\r\n\u2028\u2029]+/g," ")
        }
        TextMetrics { id: measurePrimary; font.pixelSize: root.pxCaption }
        TextMetrics { id: measureSource; font.pixelSize: root.pxSource }
        function lineWidth(metrics, text, weight) {
            metrics.font.family = root.captionFont(text)
            metrics.font.weight = weight
            metrics.text = singleLine(text)
            return metrics.advanceWidth*root.radioTextScale(metrics.font.pixelSize)
        }
        function measureWidth(value) {
            const lead = speakerWidth(value.text ? root.speakerLabel(value.role) : "")
            const primary = lineWidth(measurePrimary, value.text, Font.Medium)
            const original = value.showEnglish ? lineWidth(measureSource, value.sourceText, root.sourceCaptionWeight(value.sourceText)) : 0
            return Math.ceil(Math.min(maxWidth,Math.max(minWidth,
                Math.max(primary,original)+(lead ? lead+inlineGap : 0)+2*horizontalPadding)))
        }
        function fitWidth() {
            if (!ready || !active || !presented.text) return
            layoutWidth = Math.max(minWidth,measureWidth(presented))
            plate.resizeFrameLater.restart()
        }
        onMinWidthChanged: plate.fitWidthLater.restart()
        onMaxWidthChanged: plate.fitWidthLater.restart()
        function stopContentMotion() {
            bodyOut.stop(); bodyIn.stop(); badgeOut.stop(); badgeIn.stop()
            channelFlash.stop(); iconFlash.stop()
        }
        function clearPresentation() {
            stopContentMotion(); widthMorph.stop(); heightMorph.stop()
            pending = null; switchPhase = "idle"
            bodyLevel = 1; bodyShiftX = 0; badgeLevel = 1
            channelPulse = 0; iconPulse = 0
            presented = {text:"",role:"",label:"",sourceText:"",showEnglish:false,provisional:false,richHtml:"",key:""}
        }
        property Timer resizeFrameLater: Timer { interval:0; onTriggered:plate.resizeFrame() }
        function resizeFrame() {
            if (!ready || !active || switchPhase === "out") return
            const w = measureWidth(presented), h = Math.ceil(captionRow.implicitHeight+26)
            if (root.reducedMotion || instantSize) {
                widthMorph.stop(); heightMorph.stop()
                frameWidthTarget = w; frameHeightTarget = h
                frameWidth = w; frameHeight = h
            } else {
                if (frameWidthTarget !== w || (!widthMorph.running && Math.abs(frameWidth-w) > 0.01)) { widthMorph.stop(); frameWidthTarget = w; widthMorph.to = w; widthMorph.restart() }
                if (frameHeightTarget !== h || (!heightMorph.running && Math.abs(frameHeight-h) > 0.01)) { heightMorph.stop(); frameHeightTarget = h; heightMorph.to = h; heightMorph.restart() }
            }
        }
        function settle(value,animate,changedRole) {
            badgeOut.stop()
            const first = !presented.text
            const continuingCandidate = value.provisional && presented.provisional && value.role === presented.role
            const newWidth = measureWidth(value)
            const candidateWidth = Math.min(maxWidth,Math.ceil(newWidth/48)*48)
            const oldWidth = layoutWidth
            instantSize = !animate && (!value.provisional || first)
            presented = value; pending = null
            layoutWidth = value.provisional ? Math.max(continuingCandidate ? oldWidth : 0,candidateWidth) : Math.max(minWidth,newWidth)
            roleSwitch = changedRole
            enterMs = 135
            switchPhase = animate ? "in" : "idle"
            if (animate) {
                bodyLevel = 0; bodyShiftX = 0
                bodyIn.restart()
                if (changedRole) { badgeIn.stop(); badgeLevel = 0.55; badgeIn.restart() }
                channelFlash.restart()
                iconFlash.restart()
            } else {
                stopContentMotion()
                bodyLevel = 1; bodyShiftX = 0; badgeLevel = 1
                channelPulse = 0; iconPulse = 0
                if(first && !root.reducedMotion) channelFlash.restart()
            }
            plate.resizeFrameLater.restart()
        }
        function commitPending() {
            if (!active || !pending) return
            settle(pending,!root.reducedMotion,pending.role !== presented.role)
        }
        function receiveCaption() {
            if (!ready) return
            if (!active || !inputCaption) return
            const value = snapshot()
            if (value.key === presented.key) {
                if (switchPhase === "out") { stopContentMotion(); pending = null; switchPhase = "idle"; bodyLevel = 1; bodyShiftX = 0; badgeLevel = 1; plate.resizeFrameLater.restart() }
                return
            }
            if (root.reducedMotion || value.provisional || !presented.text) {
                settle(value,false,value.role !== presented.role)
                return
            }
            if (pending && value.key === pending.key) return
            pending = value
            const changedRole = value.role !== presented.role
            roleSwitch = changedRole
            if (switchPhase !== "out") {
                bodyIn.stop(); bodyOut.stop(); widthMorph.stop(); heightMorph.stop()
                switchPhase = "out"; fadeStartedAt = Date.now()
                const nextWidth=measureWidth(value)
                if (nextWidth>frameWidth) {
                    frameWidthTarget=nextWidth
                    widthMorph.to=nextWidth
                    widthMorph.restart()
                }
                bodyOut.restart()
            }
            if (changedRole && !badgeOut.running) {
                badgeIn.stop(); badgeOut.duration = Math.max(1,80-(Date.now()-fadeStartedAt)); badgeOut.restart()
            }
            if (!changedRole && badgeOut.running) { badgeOut.stop(); badgeLevel = 1 }
        }
        function finishMotionNow() {
            if (!active) { clearPresentation(); return }
            const value = snapshot()
            if (value.key !== presented.key) { settle(value,false,false); return }
            stopContentMotion(); pending = null; switchPhase = "idle"
            bodyLevel = 1; bodyShiftX = 0; badgeLevel = 1
            channelPulse = 0; iconPulse = 0; instantSize = true
            resizeFrame()
        }

        NumberAnimation { id: bodyOut; target: plate; property: "bodyLevel"; to: 0; duration: 80; easing.type: Easing.InOutSine; onFinished: plate.commitPending() }
        NumberAnimation { id: badgeOut; target: plate; property: "badgeLevel"; to: 0.55; duration: 80 }
        ParallelAnimation {
            id: bodyIn
            NumberAnimation { target: plate; property: "bodyLevel"; to: 1; duration: plate.enterMs; easing.type: Easing.OutCubic }
            NumberAnimation { target: plate; property: "bodyShiftX"; to: 0; duration: plate.enterMs; easing.type: Easing.OutCubic }
            onFinished: { if (plate.switchPhase === "in") plate.switchPhase = "idle" }
        }
        NumberAnimation { id: badgeIn; target: plate; property: "badgeLevel"; to: 1; duration: 140; easing.type: Easing.OutCubic }
        NumberAnimation { id: channelFlash; target: plate; property: "channelPulse"; from: 1; to: 0; duration: 140; easing.type: Easing.OutCubic }
        NumberAnimation { id: iconFlash; target: plate; property: "iconPulse"; from: 1; to: 0; duration: 140; easing.type: Easing.OutCubic }
        NumberAnimation { id: widthMorph; target: plate; property: "frameWidth"; duration: 245; easing.type: Easing.OutCubic }
        NumberAnimation { id: heightMorph; target: plate; property: "frameHeight"; duration: 245; easing.type: Easing.OutCubic }
        Connections {
            target: root
            function onShowSourceTextChanged() { plate.receiveCaptionLater.restart() }
            function onUiFontChanged() { plate.fitWidthLater.restart() }
            function onSuitReadyChanged() { plate.fitWidthLater.restart() }
            function onLocaleChanged() { plate.fitWidthLater.restart() }
            function onEnglishFontChanged() { plate.fitWidthLater.restart() }
            function onReducedMotionChanged() {
                if (root.reducedMotion) {
                    plate.finishMotionNow()
                }
            }
        }
        property Timer receiveCaptionLater: Timer { interval:0; onTriggered:plate.receiveCaption() }
        onInputCaptionChanged: plate.receiveCaptionLater.restart()
        onActiveChanged: {
            if (!ready) return
            if (active) plate.receiveCaptionLater.restart()
            else { stopContentMotion(); pending = null; switchPhase = "idle" }
        }
        Component.onDestruction: ready = false
        Component.onCompleted: { ready = true; if (root.reducedMotion) receiveCaption(); else plate.receiveCaptionLater.restart() }
        width: Math.min(maxWidth,Math.max(minWidth,root.reducedMotion ? layoutWidth : frameWidth))
        // PF7: use live polished metrics in the editor, including its first rendered frame.
        height: root.reducedMotion ? Math.ceil(captionRow.implicitHeight + 26) : Math.ceil(frameHeight)
        visible: shown

        Rectangle {
            id: bgRect
            objectName: "policeCaptionSurface"
            readonly property bool videoCover: plate.visible && plate.opacity > 0.01
            readonly property bool passiveVideoCover: true
            readonly property real coverRadius: radius

            x: root.radioAlignRight ? plate.width-width : 0
            y: root.radioAnchoredBelow ? plate.height-height : 0
            width: root.revealWidth(plate.width,platePresence.progress)
            height: plate.rowSpace
            radius: root.captionCornerRadius
            antialiasing: true
            color: root.cCaptionBg
            border.width: 0
            clip: true

            gradient: Gradient {
                GradientStop {position:0;color:Qt.rgba(25/255,37/255,60/255,root.radioBackground)}
                GradientStop {position:1;color:Qt.rgba(11/255,18/255,33/255,root.radioBackground)}
            }
            Rectangle {
                id: channelChip
                x: 7; y: 7; width: plate.badgeReserve+22; height: Math.max(0,parent.height-14)
                radius: 10; antialiasing:true
                readonly property color tone: channelTone.value
                color: Qt.rgba(tone.r,tone.g,tone.b,.115*root.radioBackground/.93)
                border.color: "transparent"
                border.width: 1
            }
            RowLayout {
                id: captionRow
                layer.enabled: false
                layer.smooth: true
                layer.textureSize: root.panelTexture(width, height, root.radioPlacement)
                objectName: "policeCaptionMainRow"
                x: plate.horizontalPadding-bgRect.x
                width: Math.max(0,plate.layoutWidth-2*plate.horizontalPadding+plate.badgeReserve-plate.speakerWidth(plate.badgeText))
                anchors.verticalCenter: parent.verticalCenter
                onImplicitHeightChanged: plate.resizeFrameLater.restart()
                spacing: plate.inlineGap

                // Center the speaker beside the full bilingual block. When only
                // one line is present, use its baseline even in bilingual mode.
                Item {
                    id: badgeCol
                    objectName: "policeCaptionIdentityLayer"
                    opacity: plate.badgeLevel
                    visible: !!plate.presented.text
                    Layout.preferredWidth: plate.badgeReserve
                    Layout.minimumWidth: plate.badgeReserve
                    Layout.maximumWidth: plate.badgeReserve
                    implicitHeight: Math.max(root.radioIconSize, captionBody.implicitHeight)
                    Layout.alignment: Qt.AlignTop
                    // AFTER v4: no badge chip. Speaker icon (20) + "역할:" in the role colour,
                    // the same size/weight as the line (GTA6 subtitle grammar).
                    Item {
                        id: channelBadge
                        objectName: "policeCaptionBadge"
                        anchors.fill: parent
                        Item {
                            id: speakerContent
                            scale: Math.min(1, parent.width / Math.max(1,width))
                            objectName: "policeCaptionSpeakerContent"
                            anchors.centerIn:parent
                            width:root.radioIconSize+6+captionBadgeLabel.implicitWidth*captionBadgeLabel.scale
                            height:parent.height
                            ClueIcon {
                                objectName: "policeCaptionSpeakerIcon"
                                y: (parent.height-height)/2
                                name: root.speakerIcon(plate.presented.role)
                                width: root.radioIconSize
                                height: root.radioIconSize
                                opacity: 0.85 + 0.15*plate.iconPulse
                            }
                            Repeater {
                                model: root.subtitleShadowTaps
                                delegate: HudText {
                                    required property var modelData
                                    scale: captionBadgeLabel.scale
                                    transformOrigin: Item.TopLeft
                                    x: captionBadgeLabel.x + modelData[0]
                                    y: captionBadgeLabel.y + modelData[1]
                                    opacity: modelData[2]
                                    text: captionBadgeLabel.text
                                    textFormat: Text.PlainText
                                    color: "#000000"
                                    font: captionBadgeLabel.font
                                }
                            }
                            HudText {
                                id: captionBadgeLabel
                                objectName: "policeCaptionBadgeLabel"
                                scale: root.radioTextScale(root.pxCaption)
                                transformOrigin: Item.TopLeft
                                x: root.radioIconSize + 6
                                TextMetrics { id: nameMetrics; font: captionBadgeLabel.font; text: captionBadgeLabel.text }
                                y: sourceTicker.visible
                                    ? parent.height/2 - (baselineOffset + nameMetrics.tightBoundingRect.y + nameMetrics.tightBoundingRect.height/2)*scale
                                    : primaryTicker.baselineOffset - baselineOffset*scale
                                text: plate.badgeText ? plate.badgeText : ""
                                textFormat: Text.PlainText
                                color: plate.presented.provisional ? root.cText2 : channelTone.value
                                font.pixelSize: root.pxCaption
                                font.weight: root.speakerWeight
                            }
                        }
                    }
                    HudText {
                        id: badgeNote
                        visible: false
                        text: root.message("provisional", (root.uiLocale==="zh-Hant"?"暫定":qsTr("暂定")))
                    }
                }
                Column {
                    id: captionBody
                    objectName: "policeCaptionBodyLayer"
                    opacity: plate.bodyLevel
                    transform: Translate { x: plate.bodyShiftX }
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignTop
                    spacing: 3

                    DispatchTicker {
                        id: primaryTicker
                        objectName: "policeCaptionPrimaryTicker"
                        layoutSettled: !widthMorph.running && !heightMorph.running
                        width: parent.width
                        text: plate.singleLine(plate.presented.text)
                        richText: plate.presented.provisional ? plate.singleLine(plate.presented.richHtml) : root.escapeHtml(text)
                        textObjectName: "policeCaptionPrimaryLine"
                        color: root.primaryCaptionInk(text)
                        font.family: root.captionFont(text)
                        font.pixelSize: root.pxCaption
                        textScale: root.radioTextScale(root.pxCaption)
                        font.weight: Font.Medium
                        centerShortText: false
                        shadowTaps: root.subtitleShadowTaps
                        running: plate.active && plate.switchPhase !== "out"
                        // Fit one complete pass inside the presenter's bounded
                        // reading lifetime, including pauses at both ends.
                        startPauseMs: 320
                        endPauseMs: 1100
                        pixelsPerSecond: Math.max(42,Math.min(210,overflow/2.1))
                        resetKey: plate.presented.key
                    }
                    DispatchTicker {
                        id: sourceTicker
                        objectName: "policeCaptionSourceTicker"
                        visible: plate.presented.showEnglish && text.length > 0
                        layoutSettled: !widthMorph.running && !heightMorph.running
                        width: parent.width
                        text: plate.singleLine(plate.presented.sourceText)
                        textObjectName: "policeCaptionSourceLine"
                        color: root.voiceInkColor
                        opacity: root.chineseCaption(text) ? 1 : 0.55
                        font.family: root.captionFont(text)
                        font.pixelSize: root.pxSource
                        textScale: root.radioTextScale(root.pxSource)
                        font.weight: root.sourceCaptionWeight(text)
                        centerShortText: false
                        shadowTaps: root.subtitleShadowTaps
                        running: plate.active && plate.switchPhase !== "out" && visible
                        startPauseMs: 320
                        endPauseMs: 1100
                        pixelsPerSecond: Math.max(42,Math.min(210,overflow/2.1))
                        resetKey: plate.presented.key
                    }
                }
            }
            Rectangle {
                objectName: "policeCaptionOutline"
                anchors.fill: parent
                radius: parent.radius
                color: "transparent"
                border.width: 1
                visible: true
                readonly property color strokeColor: root.cCaptionStroke
                antialiasing: true
                border.color: Qt.rgba(channelTone.value.r,channelTone.value.g,channelTone.value.b,.86)
                z: 5
            }

        }
    }
}
