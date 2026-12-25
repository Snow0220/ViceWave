// SPDX-License-Identifier: GPL-3.0-only
// Passive song presentation. The worker selects cues on the playback audio clock.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root
    objectName: "radioLyricsOverlay"
    property rect videoRect: Qt.rect(0,0,width,height)
    property var music: null
    property var spectrumConfig:[0,0,100,100,0xffffff]
    property real textOpacity:1
    property color songInk:"#ffffff"
    readonly property bool useTint: !Qt.colorEqual(songInk,"#ffffff")
    readonly property color secondaryInk: useTint ? Qt.darker(songInk,1.10) : "#E5E5E5"
    property string position: "right"
    property int displayMode: 0
    property int sizePreset: 1
    property real bottomInset: 0
    property rect topObstacle: Qt.rect(0,0,0,0)
    property bool reducedMotion: false
    // Existing display hosts pass this when loading the lyric overlay.
    property real pixelRatio: 1
    property var placement: null
    readonly property real footWidth: placement?.width ?? 1920
    readonly property real footHeight: placement?.height ?? 1080
    readonly property real hudScale: Math.max(0,Math.min(videoRect.width/1920,videoRect.height/1080))*(placement?.scale ?? 1)
    readonly property real canvasLeft: videoRect.x+(placement ? placement.x*videoRect.width : (videoRect.width-1920*hudScale)/2)
    readonly property real canvasTop: videoRect.y+(placement ? placement.y*videoRect.height : (videoRect.height-1080*hudScale)/2)
    property bool topTrack:false
    property real cursorMs:-1
    readonly property real playSeconds:cursorMs>=0 ? cursorMs/1000 : Number(music?.positionSeconds)
    // Line-level timing. No per-word timestamps are available in VSNAT03.
    readonly property bool sweepEnabled:!reducedMotion && currentCue && sideCueSpan>0 && isFinite(playSeconds) && playSeconds>=Number(currentCue.startSeconds)-.1
    // Hold the fully lit text for the final tenth. Keep the reading band on the full cue clock.
    readonly property real sweepSeconds: sideCueSpan * 0.90
    readonly property real sungFraction: sweepEnabled ? Math.max(0,Math.min(1,(playSeconds-Number(currentCue.startSeconds))/sweepSeconds)) : 1
    readonly property bool horizontal: position === "bottom"
    readonly property bool sideLyrics: position === "right" || position === "left"
    readonly property real pastLyricScale: .60
    readonly property real nextLyricScale: .66
    readonly property real sidePanelWidth: 360
    readonly property real sidePanelX: placement ? 18 : position === "left" ? 1920*.015 : 1920*(1-.015)-sidePanelWidth
    readonly property bool hasTrack: !!music && music.visible !== false && String(music.audioId || "").length > 0
    readonly property int currentCueIndex: hasTrack ? Number(music.currentIndex === undefined ? -1 : music.currentIndex) : -1
    readonly property var lyricCues: hasTrack && music.cues ? music.cues : []
    readonly property var currentCue: lyricCues.find(c => Number(c.index) === currentCueIndex) || null
    readonly property string currentText: currentCue ? primary(currentCue.original,currentCue.translation) : ""
    // In a gap the worker sends at most two neighbors and no current cue.
    readonly property var contextCues: currentCueIndex < 0 && sideLyrics
        ? lyricCues.filter(c => primary(c.original,c.translation).trim().length > 0) : []
    readonly property bool hasContext: contextCues.length > 0
    readonly property int pastContextIndex: {
        const first = contextCues[0]
        return first && (contextCues.length > 1 || Number(first.endSeconds) <= Number(music?.positionSeconds))
            ? Number(first.index) : -1
    }
    readonly property real targetScrollIndex: currentCueIndex >= 0 ? currentCueIndex
        : !contextCues.length ? -1 : pastContextIndex >= 0 ? pastContextIndex+.5 : Number(contextCues[0].index)-.5
    readonly property real mainFontPx: [26,30,34][Math.max(0,Math.min(2,sizePreset))]
    readonly property real englishFontPx: [22,25,28][Math.max(0,Math.min(2,sizePreset))]
    readonly property real englishSecondaryPx: [17,20,23][Math.max(0,Math.min(2,sizePreset))]
    FontLoader { id: chineseRegular; source: "fonts/SourceHanSansSC-Regular.otf" }
    FontLoader { id: englishRegular; source: "fonts/RobotoCondensed-Regular.ttf" }
    FontLoader { id: englishItalic; source: "fonts/RobotoCondensed-Italic.ttf" }
    FontLoader { id: chineseMedium; source: "fonts/SourceHanSansSC-Medium.otf" }
    FontLoader { id: englishMedium; source: "fonts/RobotoCondensed-Medium.ttf" }
    readonly property string uiFont: chineseRegular.status === FontLoader.Ready ? chineseRegular.name : "Microsoft YaHei UI"
    readonly property string englishFont: englishRegular.status === FontLoader.Ready ? "Roboto Condensed" : "sans-serif"
    function hasHan(text) {
        return /[\u3400-\u9fff\uf900-\ufaff\u{20000}-\u{323af}]/u.test(text)
    }
    function lyricFont(text) { return hasHan(text) ? uiFont : englishFont }
    function lyricSize(text) { return hasHan(text) ? mainFontPx : englishFontPx }
    function secondarySize(text) { return hasHan(text) ? mainFontPx : englishSecondaryPx }
    readonly property real designBottom: hudScale > 0 ? Math.min(1080,(height-bottomInset-canvasTop)/hudScale) : 0
    readonly property rect lyricsRect: geometry()
    readonly property bool hasLyrics: hasTrack && (currentText.trim().length > 0 || hasContext)
        && lyricsRect.width > 0 && lyricsRect.height >= 64
    readonly property real metadataGap: 10
    readonly property real metadataY: horizontal ? (12) : placement ? 12 : lyricsRect.y-metaColumn.height-metadataGap
    readonly property bool metadataVisible: horizontal ? (hasTrack && String(music.title || "").trim().length>0) : hasTrack && sideLyrics
        && (placement || metadataY+metaColumn.height <= Math.min(1080*.748,designBottom))
    readonly property real dividerExtent: !wave16.visible?0:wave16.mode===0?(horizontal?29:54):(horizontal?30:70)
    readonly property bool hasContent: hudScale > 0 && (hasLyrics || metadataVisible)
    readonly property rect lyricsBounds: Qt.rect(canvasLeft+lyricsRect.x*hudScale,canvasTop+lyricsRect.y*hudScale,
                                               lyricsRect.width*hudScale,lyricsRect.height*hudScale)
    readonly property rect metadataBounds: metadataVisible ? Qt.rect(canvasLeft+metaColumn.x*hudScale,
        canvasTop+metadataY*hudScale,metaColumn.width*hudScale,metaColumn.height*hudScale) : Qt.rect(0,0,0,0)
    property string loadedAudioId: ""
    property real arrival: 1
    NumberAnimation {
        id: trackIn
        target: root; property: "arrival"; from: 0; to: 1
        duration: 210; easing.type: Easing.OutCubic
    }
    onReducedMotionChanged: if (reducedMotion) { trackIn.stop(); arrival=1 }
    property real loadedScrollIndex: -1
    property bool animateMoves: false
    property real scrollIndex: -1
    readonly property real displayedScrollIndex: reducedMotion ? targetScrollIndex : scrollIndex
    readonly property real sideCueEnd: {
        if (!currentCue) return 0
        const next = lyricCues.find(c => Number(c.index) === currentCueIndex+1)
        const start = Number(currentCue.startSeconds)
        const end = Number(currentCue.endSeconds)
        return next && Number(next.startSeconds) > start ? Math.min(end,Number(next.startSeconds)) : end
    }
    readonly property real sideCueSpan: currentCue ? sideCueEnd-Number(currentCue.startSeconds) : 0
    readonly property real sideCueRemainingMs: {
        if (!currentCue) return 0
        const start=Number(currentCue.startSeconds), at=Number(music?.positionSeconds)
        return Math.max(0,1000*(sideCueEnd-(Number.isFinite(at) ? Math.max(start,at) : start)))
    }
    // A late cue must not spend another full transition chasing the audio.
    property int moveBudget: 300
    readonly property int sideScrollDuration: {
        const span=sideCueSpan
        return span > 0 ? Math.round(Math.min(300,span*420)) : 300
    }
    FontMetrics {
        id: lyricMetrics
        font.family: root.lyricFont(root.currentText || "字")
        font.pixelSize: root.lyricSize(root.currentText || "字")
        font.weight: Font.Normal
    }
    FontMetrics {
        id: sourceMetrics
        readonly property string source: root.currentCue ? String(root.currentCue.original || "") : ""
        font.family: root.lyricFont(source)
        font.pixelSize: root.secondarySize(source)
        font.italic: !root.hasHan(source)
        font.weight: Font.Normal
    }
    // The lower subtitle band must stay clear of the original dialogue.
    // Fit only the bilingual pair when the selected fonts exceed that band.
    readonly property real bottomPairScale: horizontal
        ? Math.max(0,Math.min(1,(lyricsRect.height-6)/(lyricMetrics.height+sourceMetrics.height+4))) : 1
    readonly property bool sideBilingual: displayMode===2 && !!currentCue
        && sourceMetrics.source.trim().length>0 && String(currentCue.translation || "").trim().length>0
        && sourceMetrics.source!==currentCue.translation
    // Measure the wrapped pair at its real display fonts before reserving any
    // space for the next lyric. This also works with ordinary cue timestamps.
    Text {
        id: sideMainMeasure
        visible:false; width:root.sidePanelWidth-6
        text:root.sideLyrics ? root.currentText : ""; textFormat:Text.PlainText; wrapMode:Text.Wrap
        font:lyricMetrics.font
    }
    Text {
        id: sideSourceMeasure
        visible:false; width:sideMainMeasure.width
        text:root.sideLyrics && root.sideBilingual ? sourceMetrics.source : ""
        textFormat:Text.PlainText; wrapMode:Text.Wrap; font:sourceMetrics.font
    }
    readonly property real sideTextRoom: Math.max(0,lyricsRect.height-10-(sideBilingual ? 4 : 0))
    readonly property bool sidePairFits: sideMainMeasure.implicitHeight
        +(sideBilingual ? sideSourceMeasure.implicitHeight : 0) <= sideTextRoom
    readonly property var sideLineLimits: {
        const main = Math.max(1,sideMainMeasure.lineCount)
        const sub = sideBilingual ? Math.max(1,sideSourceMeasure.lineCount) : 0
        const mainHeight = sideMainMeasure.implicitHeight
        const subHeight = sub ? sideSourceMeasure.implicitHeight : 0
        const room = sideTextRoom
        if (sidePairFits) return [main,Math.max(1,sub)]
        // Exceptional cues still have a bounded layout. In bilingual mode
        // reserve room for both languages, then give the main line priority.
        const mainStep = Math.max(1,mainHeight/main)
        const subStep = sub ? Math.max(1,subHeight/sub) : 0
        const reserve = sub ? Math.min(subHeight,Math.max(subStep,room/3)) : 0
        const a = Math.max(1,Math.min(main,Math.floor((room-reserve)/mainStep)))
        const b = sub ? Math.max(1,Math.min(sub,Math.floor((room-a*mainStep)/subStep))) : 1
        return [a,b]
    }
    readonly property Item sideCurrentRow: {
        if (sideLyrics && currentCueIndex>=0) {
            for (let i=0;i<verticalRows.count;++i) {
                const row=verticalRows.itemAt(i)
                if (row && row.cueNumber===currentCueIndex) return row
            }
        }
        return null
    }
    readonly property real currentLyricHeight: {
        for (let i=0;i<verticalRows.count;++i) {
            const line=verticalRows.itemAt(i)
            if (line && line.current) return Math.max(line.textHeight,lyricMetrics.height)
        }
        return lyricMetrics.height
    }
    readonly property real neighborExtent: {
        let height=lyricMetrics.height*nextLyricScale
        for (let i=0;i<verticalRows.count;++i) {
            const line=verticalRows.itemAt(i)
            if (line && (hasContext || Math.abs(line.cueNumber-currentCueIndex)===1))
                height=Math.max(height,line.textHeight*(line.beforeCenter ? pastLyricScale : nextLyricScale))
        }
        return height
    }
    property real rowHeight: sideLyrics ? 0 : horizontal ? lyricsRect.height
        : Math.min(currentLyricHeight/2+neighborExtent/2+16,
                   Math.max(0,(lyricsRect.height-neighborExtent-8)/2))
    Behavior on rowHeight {
        enabled: !root.sideLyrics && root.animateMoves && !root.reducedMotion
        NumberAnimation { duration:380; easing.type:Easing.InOutCubic }
    }
    Behavior on scrollIndex {
        enabled: root.animateMoves && !root.reducedMotion
        NumberAnimation {
            id: rowMotion
            duration: root.moveBudget
            easing.type: Easing.InOutSine
        }
    }
    enabled: false
    focus: false
    activeFocusOnTab: false

    function primary(original,translation) {
        const source=String(original || ""), zh=String(translation || "")
        return displayMode === 1 ? source : zh.trim() ? zh : source
    }
    function geometry() {
        if (placement) return horizontal ? Qt.rect(0, 62, footWidth, 100)
            : Qt.rect(sidePanelX, 96, sidePanelWidth, footHeight-114)
        let r=position === "top" ? Qt.rect(1920*.34,1080*.06,1920*.32,1080*.16)
            : horizontal ? Qt.rect(1920*.22,1080*.872,1920*.56,1080*.078)
            : Qt.rect(sidePanelX,1080*.34,sidePanelWidth,1080*.28)
        if (hudScale <= 0) return Qt.rect(0,0,0,0)
        const o=Qt.rect((topObstacle.x-canvasLeft)/hudScale,(topObstacle.y-canvasTop)/hudScale,
                        topObstacle.width/hudScale,topObstacle.height/hudScale)
        const contentTop=position === "left" ? r.y-metaColumn.height-metadataGap : r.y
        const overlap=o.width>0 && o.height>0 && r.x<o.x+o.width && r.x+r.width>o.x && contentTop<o.y+o.height && r.y+r.height>o.y
        if (overlap && position === "left") r.y=Math.max(r.y,o.y+o.height+24+metaColumn.height+metadataGap)
        if (overlap && position === "top") {
            const start=Math.max(r.x,o.x+o.width+16), remaining=1920*.72-start
            if (remaining >= 400) { r.x=start; r.width=Math.min(r.width,remaining) }
            else r.y=Math.max(r.y,o.y+o.height+16)
        }
        const bottom=horizontal ? Math.min(1080*.95,designBottom) : Math.min(1080*.748,designBottom)
        r.height=Math.max(0,Math.min(r.height,bottom-r.y))
        if (r.height < (position === "top" ? 170 : 64)) r.height=0
        return r
    }
    function findCue(number) {
        for (let i=0;i<cueModel.count;++i) if (cueModel.get(i).cueNumber === number) return i
        return -1
    }
    function syncCues() {
        const id=hasTrack ? String(music.audioId) : ""
        if (id!==loadedAudioId) {
            trackIn.stop()
            // Recreating the view after a missed heartbeat or F1 must not fade
            // the middle of the same song in from zero again.
            if (id && visible && !reducedMotion && (loadedAudioId || Number(music?.positionSeconds)<.35)) trackIn.start()
            else arrival=1
        }
        const rows=currentCueIndex<0 ? contextCues : lyricCues
        const target=targetScrollIndex
        const replace=id!==loadedAudioId || !rows.length || !cueModel.count || target<loadedScrollIndex
            || target-loadedScrollIndex>1
        if (replace || target!==loadedScrollIndex) {
            const late=currentCue ? Math.max(0,Math.round(1000*(Number(music?.positionSeconds)-Number(currentCue.startSeconds)))) : 0
            moveBudget=Math.max(0,sideScrollDuration-(Number.isFinite(late) ? late : 0))
            animateMoves=!replace && !reducedMotion && moveBudget>=65
            if (!animateMoves) rowMotion.stop()
        }
        if (replace) cueModel.clear()
        // Position rows by cue number, not by a rebuilt Column's accumulated
        // height. Pruning off-screen rows therefore cannot reset the scroll.
        for (let i=cueModel.count-1;i>=0;--i) {
            const n=cueModel.get(i).cueNumber
            if (currentCueIndex<0 ? !rows.some(c => Number(c.index)===n) : Math.abs(n-currentCueIndex)>2)
                cueModel.remove(i)
        }
        for (const cue of rows) {
            const data={cueNumber:Number(cue.index),sourceText:String(cue.original || ""),translatedText:String(cue.translation || "")}
            const at=findCue(data.cueNumber)
            if (at<0) cueModel.append(data)
            else if (cueModel.get(at).sourceText!==data.sourceText || cueModel.get(at).translatedText!==data.translatedText) cueModel.set(at,data)
        }
        scrollIndex=target
        loadedAudioId=id; loadedScrollIndex=target
    }
    onMusicChanged: {
        // Invalidate the previous delegates before a new title can paint.
        if (loadedAudioId!==String(music?.audioId || "")) {
            animateMoves=false
            cueModel.clear()
        }
        Qt.callLater(syncCues)
    }
    onContextCuesChanged: Qt.callLater(syncCues)
    onPositionChanged: {
        animateMoves=false
        rowMotion.stop()
        scrollIndex=targetScrollIndex
        Qt.callLater(syncCues)
    }
    Component.onCompleted: Qt.callLater(syncCues)
    ListModel { id: cueModel; objectName:"lyricsCueModel" }

    // The preview elides after two lines. The scroll uses the original wrapped
    // text, so even the characters replaced by the ellipsis pass through.
    component ReadingBand: Item {
        id: band
        property alias text: head.text
        property alias font: head.font
        property alias textColor: head.color
        property real progress: 0
        height: head.implicitHeight+6
        Text {
            id: head
            objectName:"lyricContinuationPreview"
            x:3; y:3; width:band.width-6
            visible:band.progress===0
            textFormat:Text.PlainText; wrapMode:Text.Wrap
            horizontalAlignment: root.position==="right" ? Text.AlignRight : Text.AlignLeft
            maximumLineCount:2; elide:Text.ElideRight
            style:Text.Outline; styleColor:"#141418"
        }
        Item {
            // Start at the line box, not in the padding above it, so the
            // previous line's descenders don't peek out at the final stop.
            y:3; width:band.width; height:band.height-6
            visible:band.progress>0
            clip:true
            Text {
                objectName:"lyricContinuationText"
                x:head.x; width:head.width
                y:-Math.max(0,implicitHeight-head.implicitHeight)*band.progress
                text:head.text; font:head.font; color:head.color
                textFormat:head.textFormat; wrapMode:head.wrapMode
                horizontalAlignment:head.horizontalAlignment
                style:head.style; styleColor:head.styleColor
            }
        }
    }

    component LyricLine: Item {
        id: line
        required property int cueNumber
        required property string sourceText
        required property string translatedText
        property bool rowHorizontal: false
        readonly property bool current: root.currentCueIndex===cueNumber
        readonly property bool inSideColumn: !rowHorizontal && root.sideLyrics
        readonly property bool beforeCenter: root.hasContext ? cueNumber===root.pastContextIndex : cueNumber<root.currentCueIndex
        readonly property real wheelPhase: root.hasContext
            ? root.targetScrollIndex-root.displayedScrollIndex+(beforeCenter ? -.65 : .65)
            : cueNumber-root.displayedScrollIndex
        readonly property real wheelAngle: Math.max(-76,Math.min(76,wheelPhase*38))*Math.PI/180
        readonly property real wheelTravel: Math.sin(wheelAngle)/Math.sin(38*Math.PI/180)
        readonly property real wheelCompression: inSideColumn || root.reducedMotion ? 1 : Math.cos(wheelAngle)
        readonly property real frontness: Math.max(0,1-Math.abs(wheelPhase))
        readonly property real wheelScale: 1-(1-root.nextLyricScale)*(1-frontness)
            -(root.nextLyricScale-root.pastLyricScale)*Math.min(1,Math.max(0,-wheelPhase))
        readonly property string primaryText: root.primary(sourceText,translatedText)
        readonly property bool showOriginal: (current || inSideColumn) && root.displayMode===2 && sourceText.trim().length>0
            && translatedText.trim().length>0 && sourceText!==translatedText
        readonly property real fontFit: showOriginal ? root.bottomPairScale : 1
        readonly property bool readingContinuation: !!reading.item && reading.item.availableMs>=2400
        // At the start of a scroll the promoted row may already use taller
        // bilingual lettering. Fit its actual transformed ink, not the old
        // row height, inside the viewport. Fade neighbors at the outer edge
        // without letting the viewport slice through their glyphs.
        readonly property real wheelCenter: viewport.height/2+wheelTravel*height
        readonly property real inkRadius: Math.min(viewport.height/2,(textHeight/2+3)*scale*wheelCompression+.5)
        readonly property real fittedCenter: Math.max(inkRadius,Math.min(viewport.height-inkRadius,wheelCenter))
        readonly property real edgeOpacity: rowHorizontal || current ? 1
            : Math.max(0,1-Math.abs(wheelCenter-fittedCenter)/Math.max(1,inkRadius*.5))
        readonly property real sideFitScale: Math.min(wheelScale,Math.max(0,viewport.height-2)/(textHeight+8))
        readonly property real sideRadius: (textHeight/2+4)*sideFitScale
        readonly property real sideFocus: viewport.height/2
        readonly property real incomingSideCenter: Math.min(viewport.height-sideRadius,
            sideFocus+56*Math.max(0,Math.min(1,wheelPhase)))
        readonly property real sideCenter: {
            if (!inSideColumn) return 0
            if (current) return incomingSideCenter
            const active=root.sideCurrentRow
            // The radii already include the scaled text and outline. Measure
            // from those edges so smaller neighbors can sit closer.
            if (active) return active.incomingSideCenter+(beforeCenter ? -1 : 1)*(active.sideRadius+8+sideRadius)
            return sideFocus+(beforeCenter ? -56*Math.min(1,Math.abs(wheelPhase)) : 28)
        }
        readonly property real sideVisibleOpacity: {
            if (current) return .45+.55*frontness
            // Fade a complete row into the edge rather than cutting glyphs.
            const edge = beforeCenter ? sideCenter-sideRadius : viewport.height-sideCenter-sideRadius
            const mask = Math.max(0,Math.min(1,edge/14))
            if (root.hasContext)
                return mask*(beforeCenter ? (root.contextCues.length===1 ? .25 : 0) : .45)
            // In reading mode the visible bands have a fixed height. The edge
            // mask above already checks whether the neighbor fits beside them.
            const readingActive=root.sideCurrentRow?.readingContinuation
            if (!root.sidePairFits && !readingActive) return 0
            if (beforeCenter && cueNumber===root.currentCueIndex-1) {
                // Keep the timed hand-off and upcoming cue, without stacking three
                // copies of a repeated chorus once the previous line has left.
                const duplicate=primaryText===root.currentText && (!showOriginal || sourceText===root.currentCue?.original)
                const outgoing=frontness*(.25+.75*Math.max(0,1+2*wheelPhase))
                return mask*Math.max(readingActive || duplicate ? 0 : .26,outgoing)
            }
            if (!beforeCenter && cueNumber===root.currentCueIndex+1)
                return mask*.45*Math.max(0,Math.min(1,2-wheelPhase))
            return 0
        }
        width: rowHorizontal ? viewport.width*.5 : viewport.width
        height: inSideColumn ? textHeight : root.rowHeight
        x: rowHorizontal ? viewport.width/2+wheelTravel*viewport.width*.345-width/2 : 0
        y: rowHorizontal ? 0 : (inSideColumn ? sideCenter : fittedCenter)-height/2
        opacity: inSideColumn ? sideVisibleOpacity : (1-Math.min(1,Math.abs(wheelPhase))*(wheelPhase<0 ? .46 : .31))
            *Math.max(0,Math.min(1,2-Math.abs(wheelPhase)))*(root.hasContext ? .75 : 1)*edgeOpacity
        scale: inSideColumn ? sideFitScale : wheelScale
        transformOrigin: root.position === "right" ? Item.Right : root.position === "left" ? Item.Left : Item.Center
        objectName: (rowHorizontal ? "horizontalLyric" : "verticalLyric")+cueNumber
        // Orthographic cylinder projection: sin moves each line along the arc,
        // cos foreshortens its glyphs. All changes share the one scroll clock;
        // separate easing here would make the type wobble behind its position.
        transform: Scale {
            origin.x:line.width/2; origin.y:line.height/2
            xScale:line.rowHorizontal ? line.wheelCompression : 1
            yScale:line.rowHorizontal ? 1 : line.wheelCompression
        }
        readonly property real textHeight: readingContinuation ? reading.height
            : primaryLine.implicitHeight+(showOriginal ? originalLine.implicitHeight+4 : 0)
        readonly property bool onscreen:rowHorizontal===root.horizontal && Math.abs(wheelPhase)<1.99 && opacity>0
        readonly property bool sweep:current && onscreen && root.sweepEnabled && !readingContinuation && primaryLine.lineCount===1 && !primaryLine.truncated
        Text {
            id: primaryLine
            objectName: line.current ? (line.rowHorizontal ? "currentHorizontalLyric" : "currentVerticalLyric") : "neighborLyric"
            x: line.rowHorizontal ? (parent.width-width)/2 : 3
            y: (line.height-line.textHeight)/2
            width: line.rowHorizontal ? viewport.width*(.25+.25*line.frontness)-12 : parent.width-6
            opacity:(line.sweep ? .77:1)
            visible:!line.readingContinuation
            text: line.primaryText; textFormat:Text.PlainText
            font.family:root.lyricFont(text)
            font.pixelSize:Math.max(1,Math.floor(root.lyricSize(text)*line.fontFit))
            font.weight:Font.Normal
            color:line.current ? (root.useTint ? root.songInk : "#FAFAFA") : root.secondaryInk
            style:Text.Outline; styleColor:"#141418"
            horizontalAlignment:line.rowHorizontal || root.position === "top" ? Text.AlignHCenter
                : root.position === "right" ? Text.AlignRight : Text.AlignLeft
            wrapMode:Text.Wrap
            maximumLineCount:line.inSideColumn && line.current ? root.sideLineLimits[0] : 1
            elide:Text.ElideRight
        }
        Item {
            objectName:line.sweep?"lyricSweep":""
            visible:line.sweep
            readonly property real span:Math.min(primaryLine.width,primaryLine.paintedWidth)
            readonly property real offset:(primaryLine.width-span)*(line.rowHorizontal ? .5 : root.position==="right"?1:0)
            x:primaryLine.x+offset-2; y:primaryLine.y-2
            width:visible ? Math.round((span+4)*root.sungFraction) : 0
            height:primaryLine.height+4;clip:true
            Text {
                x:2-parent.offset;y:2
                width:primaryLine.width; font:primaryLine.font; text:primaryLine.text
                color:primaryLine.color; textFormat:Text.PlainText
                horizontalAlignment:primaryLine.horizontalAlignment
                style:Text.Outline;styleColor:"#141418"
            }
        }
        Text {
            id: originalLine
            opacity:1
            objectName:"lyricOriginal"+line.cueNumber
            x:primaryLine.x; y:primaryLine.y+primaryLine.implicitHeight+4; width:primaryLine.width
            visible:line.showOriginal && !line.readingContinuation
            text:line.sourceText; textFormat:Text.PlainText
            font.family:root.lyricFont(text); font.pixelSize:Math.max(1,Math.floor(root.secondarySize(text)*line.fontFit))
            font.italic:!root.hasHan(text)
            font.weight:Font.Normal; color:root.secondaryInk; style:Text.Outline; styleColor:"#141418"
            horizontalAlignment:primaryLine.horizontalAlignment
            wrapMode:Text.Wrap
            maximumLineCount:line.inSideColumn && line.current ? root.sideLineLimits[1] : 1
            elide:Text.ElideRight
        }
        Loader {
            id: reading
            active:line.inSideColumn && line.current && !root.reducedMotion && root.sideCueSpan>=2.4
                && (sideMainMeasure.lineCount>2 || (line.showOriginal && sideSourceMeasure.lineCount>2))
            visible:line.readingContinuation
            width:line.width
            sourceComponent:Item {
                id: continuation
                objectName:"lyricContinuation"
                implicitHeight:mainBand.height+(line.showOriginal ? sourceBand.height : 0)
                // Capture the time budget once per cue. A fresh recognition
                // snapshot of the same cue must not restart the reading motion.
                property real availableMs:0
                property real progress:0
                readonly property int extraLines: Math.max(0,sideMainMeasure.lineCount-4,
                    line.showOriginal ? sideSourceMeasure.lineCount-4 : 0)
                Component.onCompleted: availableMs=root.sideCueRemainingMs
                SequentialAnimation {
                    running:continuation.availableMs>=2400
                    PauseAnimation {
                        duration:Math.round(continuation.availableMs*(continuation.extraLines>0 ? .28 : .42))
                    }
                    NumberAnimation {
                        target:continuation; property:"progress"; from:0; to:1
                        duration:Math.round(Math.min(continuation.availableMs*.52,420+continuation.extraLines*420))
                        easing.type:continuation.extraLines>0 ? Easing.Linear : Easing.InOutCubic
                    }
                }
                ReadingBand {
                    id:mainBand
                    width:continuation.width
                    text:primaryLine.text; font:primaryLine.font; textColor:primaryLine.color
                    progress:continuation.progress
                }
                ReadingBand {
                    id:sourceBand
                    y:mainBand.height; width:continuation.width
                    visible:line.showOriginal
                    text:originalLine.text; font:originalLine.font; textColor:originalLine.color
                    progress:continuation.progress
                }
            }
        }
    }

    Item {
        id: videoClip
        x:root.videoRect.x; y:root.videoRect.y; width:root.videoRect.width; height:root.videoRect.height; clip:true
        Item {
            id: canvas
            opacity: root.arrival
            transform: Translate { y: (1-root.arrival)*6*root.hudScale }
            width:1920; height:1080; scale:root.hudScale; transformOrigin:Item.TopLeft
            x:root.canvasLeft-root.videoRect.x; y:root.canvasTop-root.videoRect.y
            Item {
                id: viewport
                opacity:root.textOpacity
                objectName:"lyricsViewport"
                x:root.lyricsRect.x; y:root.lyricsRect.y; width:root.lyricsRect.width; height:root.lyricsRect.height
                visible:root.hasLyrics && root.loadedAudioId===String(root.music?.audioId || ""); clip:true
                Item {
                    id: verticalFlow
                    objectName: "verticalLyricsFlow"
                    visible:!root.horizontal
                    width:viewport.width; height:viewport.height
                    Repeater { id: verticalRows; model:root.horizontal ? null : cueModel; LyricLine {} }
                }
                Item {
                    id: horizontalFlow
                    objectName: "horizontalLyricsFlow"
                    visible:root.horizontal
                    width:viewport.width; height:viewport.height
                    Repeater { model:root.horizontal ? cueModel : null; LyricLine { rowHorizontal:true } }
                }
            }
            Column {
                id: metaColumn
                opacity:root.textOpacity
                objectName:"songMetadata"
                visible:root.metadataVisible
                x:root.horizontal?(root.footWidth-width)/2:root.sidePanelX; y:root.metadataY; width:root.horizontal?480:root.sidePanelWidth; spacing:3
                Item {
                    id: songHeader
                    width:parent.width; height:Math.max(songTitle.implicitHeight, inlineArtist.visible ? inlineArtist.implicitHeight : 0)
                    readonly property real joinedWidth: songTitle.width+(inlineArtist.visible ? inlineArtist.width+12 : 0)
                    Text {
                        id: inlineArtist
                        objectName:"songArtistInline"
                        visible:root.horizontal && text.length>0
                        text:root.hasTrack && String(root.music.artist || "").trim() ? "·   "+String(root.music.artist).trim() : ""
                        textFormat:Text.PlainText
                        x:songTitle.x+songTitle.width+12
                        y:songTitle.baselineOffset-baselineOffset
                        width:Math.min(implicitWidth,parent.width*.43)
                        font.family:root.lyricFont(text);font.pixelSize:root.mainFontPx*.55
                        font.italic:!root.hasHan(text); color:"#e2e4ea"; style:Text.Outline;styleColor:"#141418"
                        elide:Text.ElideRight; maximumLineCount:1
                    }
                    Text {
                        id: songTitle
                        objectName:"songTitle"
                        x:root.horizontal ? (parent.width-songHeader.joinedWidth)/2 : root.position === "left" ? 0 : parent.width-width
                        width:Math.min(implicitWidth,parent.width-(inlineArtist.visible ? inlineArtist.width+12 : 0))
                        text:root.hasTrack ? String(root.music.title || "") : ""
                        textFormat:Text.PlainText
                        font.family:root.hasHan(text)
                            ? (chineseMedium.status === FontLoader.Ready ? chineseMedium.name : root.uiFont)
                            : (englishMedium.status === FontLoader.Ready ? "Roboto Condensed" : root.englishFont)
                        font.pixelSize:root.mainFontPx*(root.horizontal ? .65:.75); font.weight:Font.Medium
                        color:"#E5E5E5"; opacity:.94; style:Text.Outline; styleColor:"#141418"
                        horizontalAlignment:root.position === "left" ? Text.AlignLeft : Text.AlignRight
                        wrapMode:root.horizontal?Text.NoWrap:Text.Wrap; maximumLineCount:root.horizontal?1:2; elide:Text.ElideRight
                    }
                }
                Text {
                    visible:!root.horizontal;objectName:"songArtist"; width:parent.width; text:root.hasTrack ? String(root.music.artist || "") : ""
                    textFormat:Text.PlainText; font.family:root.lyricFont(text); font.pixelSize:root.mainFontPx*.5625; font.weight:Font.Normal
                    color:"#C4C4C8"; opacity:.65; style:Text.Outline; styleColor:"#141418"
                    horizontalAlignment:root.position === "left" ? Text.AlignLeft : Text.AlignRight
                    wrapMode:Text.Wrap; maximumLineCount:2; elide:Text.ElideRight
                }
            }
            SpectrumStrip {
                id: wave16
                objectName:"songMetadataDivider"
                config:root.spectrumConfig
                songInk:root.songInk
                centered:root.horizontal
                rightSide:root.position==="right"
                still:root.reducedMotion
                enabledForSong:root.metadataVisible && root.opacity>0 && (root.textOpacity>0 || config[0]!==0)
                x:centered ? (root.footWidth-width)/2 : root.sidePanelX+(rightSide ? root.sidePanelWidth-width : 0)
                y:metaColumn.y+metaColumn.height+(centered?(mode===0?19:15):44)-height/2
            }
        }
    }
}
