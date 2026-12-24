// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
Canvas {
    id: strip
    // style: classic, columns, peaks, mirror, off. No access to the system audio device.
    property var config: [0,0,100,100,0xffffff]
    property color songInk: "#ffffff"
    property bool centered: false
    property bool rightSide: false
    property bool still: false
    property bool enabledForSong: true
    readonly property int mode: config[0]
    readonly property int choice: config[1]
    readonly property bool gradientInk: choice===1 || (choice===0 && mode!==0)
    readonly property real light: config[3]/100
    readonly property color ink: choice===9 ? "#"+Number(config[4]).toString(16).padStart(6,"0")
        : choice>=3 ? ["#ffffff","#ffd580","#ff91bc","#d9b1ff","#9bbeff","#73f2d0"][choice-3]
        : choice===0 && Qt.colorEqual(songInk,"#ffffff") ? "#fafafa" : songInk
    property real phase: 0
    property real gain:5
    property real destination:5
    property int steps:0
    opacity:config[2]/100
    visible:enabledForSong && mode!==4 && opacity>0 && light>0
    height:mode===0 ? 20 : 52
    width:centered ? 340 : mode===0 ? 180 : 193
    function repaint() { if (visible && available) requestPaint() }
    onVisibleChanged:repaint()
    onAvailableChanged:repaint()
    onConfigChanged:repaint()
    onInkChanged:repaint()
    onRightSideChanged:repaint()
    onCenteredChanged:repaint()
    onWidthChanged:repaint()
    onHeightChanged:repaint()
    onStillChanged:repaint()
    Timer {
        objectName:strip.objectName==="songMetadataDivider"?"songWaveTimer":"menuSpectrumTimer"
        interval:42; repeat:true
        running:strip.visible && strip.available && !strip.still && strip.enabledForSong
        onTriggered:{
            if (strip.steps<=0) {
                strip.destination=2.5+Math.random()*5.5
                strip.steps=5+Math.floor(Math.random()*6)
            }
            strip.gain+=(strip.destination-strip.gain)/strip.steps
            strip.steps--
            strip.phase=(strip.phase+.042)%(Math.PI*2)
            strip.requestPaint()
        }
    }
    function tone(c,alpha) {
        return Qt.rgba(Math.min(1,c.r*light),Math.min(1,c.g*light),Math.min(1,c.b*light),alpha)
    }
    function pen(ctx,z){
        const g=ctx.createLinearGradient(0,0,width,0)
        g.addColorStop(0,tone(ink,0)); g.addColorStop(1,tone(ink,0))
        if (gradientInk) {
            const shift=.077*Math.sin(z)
            g.addColorStop(.10,tone(Qt.rgba(.60,.97,.92,1),1))
            g.addColorStop(.29+shift,tone(Qt.rgba(.64,.86,1,1),1))
            g.addColorStop(.46+shift,tone(Qt.rgba(.78,.72,1,1),1))
            g.addColorStop(.63+shift,tone(Qt.rgba(1,.72,.86,1),1))
            g.addColorStop(.83+shift,tone(Qt.rgba(.73,.75,1,1),1))
            g.addColorStop(.94,tone(Qt.rgba(.57,.92,.94,1),1))
        } else {
            const edge=mode===0?.3:.14
            g.addColorStop(edge,tone(ink,1));g.addColorStop(1-edge,tone(ink,1))
        }
        return g
    }
    // Build only the active pattern. Store the few band weights that contribute
    // to a given x. No per-frame convolution, blur surface or full-screen effect.
    readonly property var profile: {
        if (!visible || mode===0 || mode===4) return null
        const a=mode===1
        const centers=a?[.137,.352,.477,.586,.797,.921]:[.079,.189,.325,.469,.536,.593,.726,.767,.828,.897,.935]
        const heights=a?[17,21,14,8,15,6]:[3.9,6.7,4.6,9.5,5,3,11,4.4,7.5,13.6,5]
        const radii=[.037,.032,.036,.042,.033,.024]
        const count=mode===2?(centered?242:176):(centered?102:66)
        let points=[]
        for(let i=0;i<=count;i++){
            const u=i/count
            let terms=[]
            for(let j=0;j<centers.length;j++){
                const radius=a?radii[j]:mode===2?.010+(j%3)*.0045:.008+(j%4)*.0032
                const d=(u-centers[j])/radius
                if(Math.abs(d)<2.4)terms.push(j,Math.exp(-d*d)*heights[j])
            }
            points.push({u:u,edge:Math.min(1,u*22,(1-u)*22),terms:terms})
        }
        return {points:points,bands:centers.length}
    }
    function stroke(ctx,px,strength){
        ctx.lineWidth=px;ctx.globalAlpha=Math.min(1,strength);ctx.stroke()
    }
    onPaint:{
        if(!visible) return
        const ctx=getContext("2d");ctx.reset()
        const z=still?0:phase
        ctx.strokeStyle=pen(ctx,z)
        ctx.beginPath()
        const bloom=Math.max(0,light-1)
        if(mode===0){
            const center=(centered?.5:rightSide?.63:.37)+(centered?.025:.075)*Math.sin(z*3)
            for(let i=0;i<=90;i++){
                const u=i/90,d=(u-center)/(centered?.117:.21)
                const y=10+(still?0:gain)*Math.exp(-d*d)*(.84*Math.sin(u*(centered?76:40.84)-z*8)+.31*Math.sin(u*(centered?98:59.69)-z*11))
                if(i)ctx.lineTo(u*width,y);else ctx.moveTo(0,y)
            }
            if(bloom>0)stroke(ctx,3.5,.28*bloom)
            stroke(ctx,1.35,.86+.28*bloom)
            return
        }
        const shape=profile
        if(!shape)return
        const m=mode,base=m===3?26:33
        let power=[]
        const dynamics=still?1:.72+.054*gain
        for(let i=0;i<shape.bands;i++){
            const x=.5+.5*Math.cos(z*8+i*1.48)
            const y=.5+.5*Math.cos(z*13+2.14*i+1)
            power.push(dynamics*(.18+.13*(1+Math.sin((i+2)*1.3+z*(i%3+2)))+.59*x*x*x*x*x+.26*y*y*y*y*y))
        }
        for(let i=0;i<shape.points.length;i++){
            const p=shape.points[i],u=p.u
            let a=0
            for(let j=0;j<p.terms.length;j+=2)a+=power[p.terms[j]]*p.terms[j+1]
            const ripple=.47+.23*Math.sin(69*u+5*z)+.16*Math.cos(126*u-6*z)+.22*Math.cos(33*u+4*z)
            const amplitude=(.29+ripple*(m===1?.45:1.05)+a*(m===1?1.08:m===2?1.7:1.28))*p.edge
            const h=Math.min(amplitude,centered?(m===3?8:15):(m===3?21:28))
            const x=5+(width-10)*u
            if(m===2) {
                if(i)ctx.lineTo(x,base-h);else ctx.moveTo(x,base-h)
            } else {
                ctx.moveTo(x,base-h)
                ctx.lineTo(x,base+(m===3?h:.08))
            }
        }
        ctx.lineCap="round";ctx.lineJoin="round"
        stroke(ctx,7.4,(m===2?.065:.04)+bloom*.16)
        stroke(ctx,3.1,(m===2?.20:.145)+bloom*.32)
        stroke(ctx,m===2?1.28:1.34,.98)
    }
}
