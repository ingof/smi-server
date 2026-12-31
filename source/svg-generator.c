/* svg-generator.c: compact, inline SVG roller-shutter visualization.
 * Slat proportions, colors and staggered vents follow Fenster_Vorlage.svg.
 * The web UI updates each slat from /SmiStatus without recreating the SVG.
 * Keep this module independent of HTTP and SMI control dispatch.
 */
#include <stdarg.h>

static int svg_add(char *dst, size_t cap, size_t *used, const char *fmt, ...) {
    int n;
    va_list ap;
    if (*used >= cap) return -1;
    va_start(ap, fmt);
    n = vsnprintf(dst + *used, cap - *used, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap - *used) return -1;
    *used += (size_t)n;
    return 0;
}

/* Return the number of characters, or -1 on buffer overflow.
 * windowStyle: 1..16. Defaults to style 1, defined in parseconf.c.
 */
static int svg_generate_window(char *dst, size_t cap, int driveIndex) {
    WINDOW_STYLE *s;
    int styleId, wings, isDoor, count, reserve, index, pane;
    double width, frame, innerX, top, innerH, pitch, innerW, outerX, outerW;
    size_t used = 0;
    int id = driveIndex;
    styleId = drive[id].windowStyle;
    if (styleId < 1 || styleId > MAX_WINDOW_STYLES) styleId = 1;
    s = &windowStyles[styleId - 1];
    wings = s->wings == 2 ? 2 : 1;
    isDoor = s->isDoor ? 1 : 0;
    /* Width is independent of frame thickness and slat pitch. */
    width = s->width == WINDOW_WIDTH_NARROW ? 88.0 :
            s->width == WINDOW_WIDTH_WIDE   ? 240.0 : 160.0;
    if (wings == 2 && !isDoor && s->width == WINDOW_WIDTH_NORMAL)
        width = 216.0; /* Two intermediate-width window panes. */
    if (isDoor && wings == 1 && s->width == WINDOW_WIDTH_NORMAL)
        width = 144.0; /* Single door approximately 10% narrower. */
    frame = 13.0;
    innerX = (300.0 - width) / 2.0;
    top = 43.0;
    innerH = isDoor ? 235.0 : 160.0;
    pitch = innerH / (isDoor ? 12.0 : 8.0);
    innerW = width;
    outerX = innerX - frame;
    outerW = width + 2.0 * frame;
    count = isDoor ? 12 : 8;
    reserve = 3;

    if (svg_add(dst,cap,&used,
        "<svg class=\"shutter shutter-window\" data-drive=\"%d\" "
        "data-count=\"%d\" data-pitch=\"%.4f\" data-innerheight=\"%.4f\" "
        "data-azimuth=\"%u\" data-latitude=\"%.6f\" data-longitude=\"%.6f\" data-door=\"%d\" "
        "viewBox=\"0 0 300 340\" width=\"30\" height=\"34\" "
        "role=\"img\" aria-label=\"Rollladenposition\">"
        "<defs>"
        "<clipPath id=\"bgclip-%d\"><rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\"/></clipPath>"
        "<linearGradient id=\"skygrad-%d\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">"
        "<stop offset=\"0%%\" stop-color=\"#a7d7f6\"/>"
        "<stop offset=\"100%%\" stop-color=\"#d6f5fa\"/>"
        "</linearGradient>"
        "<linearGradient id=\"nightgrad-%d\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">"
        "<stop offset=\"0%%\" stop-color=\"#172331\"/>"
        "<stop offset=\"100%%\" stop-color=\"#303D4A\"/>"
        "</linearGradient>"
        "<linearGradient id=\"twilightgrad-%d\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">"
        "<stop offset=\"0%%\" stop-color=\"#9cb9d1\"/>"
        "<stop offset=\"100%%\" stop-color=\"#f0aa72\"/>"
        "</linearGradient>"
        "<radialGradient id=\"sunglow-%d\">"
        "<stop offset=\"0%%\" stop-color=\"#ffef72\" stop-opacity=\"0.75\"/>"
        "<stop offset=\"50%%\" stop-color=\"#ffe366\" stop-opacity=\"0.32\"/>"
        "<stop offset=\"100%%\" stop-color=\"#ffe366\" stop-opacity=\"0\"/>"
        "</radialGradient>"
        "<linearGradient id=\"grassgrad-%d\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">"
        "<stop offset=\"0%%\" stop-color=\"#98cf42\"/>"
        "<stop offset=\"100%%\" stop-color=\"#4d9d36\"/>"
        "</linearGradient>"
        "</defs>"
        "<rect class=\"window-wall\" width=\"300\" height=\"340\" fill=\"#%s\"/>"
        "<rect class=\"window-sky\" x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#b9fffe\" data-skyid=\"%d\"/>",
        id,count,pitch,innerH,drive[id].direction,siteLatitude,siteLongitude,isDoor,
        id,innerX,top,innerW,innerH,id,id,id,id,id,s->wallColor,innerX,top,innerW,innerH,id) != 0) return -1;

    /* The sun is always behind grass, hedge, shutters and window frame,
     * but in front of the sky. Each window uses its own azimuth and coordinates.
     * Its SVG position is updated client-side from the real date and time.
     */
    if (svg_add(dst,cap,&used,
        "<g id=\"sun-%d\" clip-path=\"url(#bgclip-%d)\" style=\"display:none\">"
        "<circle id=\"sunhalo-%d\" cx=\"0\" cy=\"0\" r=\"23\" fill=\"url(#sunglow-%d)\"/>"
        "<circle id=\"suncore-%d\" cx=\"0\" cy=\"0\" r=\"6.5\" fill=\"#fff053\"/>"
        "</g>",
        id,id,id,id,id) != 0) return -1;

    /* Background remains behind every movable slat, including for doors.
     * Hedge sits immediately above the grass at a fixed horizon.
     */
    {
        double horizon = top + innerH * (isDoor ? 0.5 : 0.67);
        double hedgeHeight = innerH * 0.065;
        if (svg_add(dst,cap,&used,
            "<g clip-path=\"url(#bgclip-%d)\">"
            "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"url(#grassgrad-%d)\"/>"
            "<path d=\"M %.3f %.3f "
            "q 6 -%.3f 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 t 12 0 "
            "v %.3f h -%.3f Z\" fill=\"#4c853b\"/></g>",
            id,innerX,horizon,innerW,top+innerH-horizon,id,
            innerX,horizon,hedgeHeight,
            hedgeHeight,innerW+40.0) != 0) return -1;
    }

    /* Every pane clips its own slats; a two-wing window has the same frame
     * thickness for its middle mullion and outer edges.
     */
    for (pane = 0; pane < wings; pane++) {
        double paneW = (innerW - (wings - 1)*frame) / wings;
        double paneX = innerX + pane*(paneW + frame);
        if (svg_add(dst,cap,&used,
            "<defs><clipPath id=\"winclip-%d-%d\">"
            "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\"/>"
            "</clipPath></defs><g clip-path=\"url(#winclip-%d-%d)\">",
            id,pane,paneX,top,paneW,innerH,id,pane) != 0) return -1;
        /* Draw bottom first, top last, so upper slats cover lower vents. */
        for (index = count - 1; index >= -reserve; --index) {
            double y = top + index*pitch;
            double offset = (index%3==0 ? 0.0 : index%3==1 ? pitch*0.25 : pitch*0.5);
            /* The dash period and rounded ends are fixed, not scaled by window width. */
            if (svg_add(dst,cap,&used,
                "<g class=\"window-slat\" data-index=\"%d\" data-base=\"%.4f\" "
                "data-pane=\"%d\" style=\"display:none\">"
                "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" "
                "fill=\"#9a9a9a\" stroke=\"#585858\" stroke-width=\"0.36\"/>"
                "<path d=\"M %.3f %.3f H %.3f\" fill=\"none\" "
                "stroke=\"#b9fffe\" stroke-width=\"1.7\" stroke-linecap=\"round\" "
                "stroke-dasharray=\"5.1 5.1\" stroke-dashoffset=\"%.3f\"/>"
                "</g>",
                index,y,pane,paneX-10.0,y,paneW+20.0,pitch,
                paneX-12.0,y+1.5,paneX+paneW+12.0,offset) != 0) return -1;
        }
        if (svg_add(dst,cap,&used,"</g>") != 0) return -1;
    }

    /* Four independent, solid-brown frame strips. Unlike a compound
     * path this never risks filling the glass opening with frame colour.
     * The shutters are clipped behind the top strip.
     */
    if (svg_add(dst,cap,&used,
        "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>"
        "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>"
        "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>"
        "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>",
        outerX,top-frame,outerW,frame,
        outerX,top+innerH,outerW,frame,
        outerX,top,frame,innerH,
        innerX+innerW,top,frame,innerH) != 0) return -1;

    if (wings == 2) {
        double midX = innerX + (innerW-frame)/2.0;
        if (svg_add(dst,cap,&used,
           "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>",
           midX,top,frame,innerH) != 0) return -1;
    }
    /* A subtle outline keeps white wall icons visible on white pages. */
    if (svg_add(dst,cap,&used,
        "<rect x=\"0.5\" y=\"0.5\" width=\"299\" height=\"339\" "
        "fill=\"none\" stroke=\"#dcdcdc\" stroke-width=\"1\" class=\"window-wall-outline\"/>"
        "</svg>") != 0) return -1;
    return (int)used;
}

/* Neutral two-wing window placeholder for groups: fixed approximately 35% shutter.
 * It carries no drive ID and is therefore never modified by the position poll.
 */
static const char *svg_generate_group_placeholder(void) {
    return
      "<svg class=\"shutter shutter-group\" viewBox=\"0 0 300 340\" "
      "width=\"30\" height=\"34\" role=\"img\" "
      "aria-label=\"Gruppe, keine Einzelposition\">"
      "<rect class=\"window-wall\" width=\"300\" height=\"340\" fill=\"#f2f2f2\"/>"
      "<rect x=\"42\" y=\"43\" width=\"216\" height=\"160\" fill=\"#e1e1e1\"/>"
      "<g fill=\"#a4a4a4\" stroke=\"#777\" stroke-width=\"0.7\">"
      "<path d=\"M42 43h216v19H42z M42 62h216v19H42z M42 81h216v18H42z\"/>"
      "</g>"
      "<g fill=\"#777\">"
      "<rect x=\"29\" y=\"30\" width=\"242\" height=\"13\"/>"
      "<rect x=\"29\" y=\"203\" width=\"242\" height=\"13\"/>"
      "<rect x=\"29\" y=\"43\" width=\"13\" height=\"160\"/>"
      "<rect x=\"258\" y=\"43\" width=\"13\" height=\"160\"/>"
      "<rect x=\"143\" y=\"43\" width=\"13\" height=\"160\"/>"
      "</g>"
      "<rect class=\"window-wall-outline\" x=\"0.5\" y=\"0.5\" "
      "width=\"299\" height=\"339\" fill=\"none\" stroke=\"#dcdcdc\" stroke-width=\"1\"/>"
      "</svg> ";
}

/* Self-contained, browser-side animation and solar geometry for every drive. */
static const char *svg_dynamic_script(void) {
  return
    "<script>\n"
    "(function(){\n"
    "\"use strict\";\n"
    "function applyTheme(mode){if(mode==='dark'||mode==='light')document.documentElement.setAttribute('data-theme',mode);else document.documentElement.removeAttribute('data-theme');}\n"
    "let theme='auto';try{const saved=localStorage.getItem('smi-theme');if(['auto','light','dark'].includes(saved))theme=saved;}catch(e){}\n"
    "applyTheme(theme);\n"
    "document.querySelectorAll('input[name=\\\"theme\\\"]').forEach(el=>{el.checked=el.value===theme;el.addEventListener('change',()=>{if(!el.checked)return;applyTheme(el.value);try{localStorage.setItem('smi-theme',el.value);}catch(e){}});});\n"
    "function applyZoom(percent){document.documentElement.style.setProperty('--page-zoom',(percent/100).toFixed(2));}\n"
    "const isSmall=matchMedia('(max-width:600px)').matches;let zoom=isSmall?64:100;try{const saved=Number(localStorage.getItem('smi-zoom'));if([50,64,75,85,100,110,125,150].includes(saved))zoom=saved;}catch(e){}\n"
    "applyZoom(zoom);const zoomControl=document.getElementById('ui-zoom');if(zoomControl){zoomControl.value=String(zoom);zoomControl.addEventListener('change',()=>{zoom=Number(zoomControl.value);applyZoom(zoom);try{localStorage.setItem('smi-zoom',String(zoom));}catch(e){}});}\n"
    "const wallsControl=document.getElementById('hide-walls');let hideWalls=false;try{hideWalls=localStorage.getItem('smi-hide-walls')==='1';}catch(e){}\n"
    "function setWalls(hidden){document.documentElement.classList.toggle('hide-walls',hidden);}\n"
    "setWalls(hideWalls);if(wallsControl){wallsControl.checked=hideWalls;wallsControl.addEventListener('change',()=>{hideWalls=wallsControl.checked;setWalls(hideWalls);try{localStorage.setItem('smi-hide-walls',hideWalls?'1':'0');}catch(e){}});}\n"
    "const RAD=Math.PI/180;\n"
    "const deg=x=>x/RAD;\n"
    "const clamp=x=>Math.max(0,Math.min(1,x));\n"
    "function sunPosition(date,latitude,longitude){\n"
    "  const jd=date.getTime()/86400000+2440587.5,n=jd-2451545;\n"
    "  const meanLongitude=(280.460+0.9856474*n)*RAD;\n"
    "  const anomaly=(357.528+0.9856003*n)*RAD;\n"
    "  const lambda=meanLongitude+(1.915*Math.sin(anomaly)+0.020*Math.sin(2*anomaly))*RAD;\n"
    "  const obliquity=(23.439-0.0000004*n)*RAD;\n"
    "  const rightAscension=Math.atan2(Math.cos(obliquity)*Math.sin(lambda),Math.cos(lambda));\n"
    "  const declination=Math.asin(Math.sin(obliquity)*Math.sin(lambda));\n"
    "  const hourAngle=(280.46061837+360.98564736629*n+longitude)*RAD-rightAscension;\n"
    "  const phi=latitude*RAD;\n"
    "  const altitude=Math.asin(Math.sin(phi)*Math.sin(declination)+Math.cos(phi)*Math.cos(declination)*Math.cos(hourAngle));\n"
    "  const azimuth=(deg(Math.atan2(Math.sin(hourAngle),Math.cos(hourAngle)*Math.sin(phi)-Math.tan(declination)*Math.cos(phi)))+540)%360;\n"
    "  const maximumAltitude=90-Math.abs(latitude-deg(declination));\n"
    "  return {altitude:deg(altitude),azimuth,maximumAltitude};\n"
    "}\n"
    "function sunForWindow(svg,when){\n"
    "  const id=svg.dataset.drive,latitude=+svg.dataset.latitude,longitude=+svg.dataset.longitude;\n"
    "  const element=document.getElementById('sun-'+id);\n"
    "  if(!element)return;\n"
    "  if(!Number.isFinite(latitude)||!Number.isFinite(longitude)||latitude>90||latitude< -90||longitude>180||longitude< -180){\n"
    "    element.style.display='none';return;\n"
    "  }\n"
    "  const pos=sunPosition(when,latitude,longitude);\n"
    "  const sky=svg.querySelector('.window-sky');\n"
    "  if(sky)sky.setAttribute('fill',pos.altitude< -1?'#303D4A':'#b9fffe');\n"
    "  const angle=((pos.azimuth-(+svg.dataset.azimuth)+540)%360)-180;\n"
    "  const opening=sky?sky.getBBox():{x:70,y:43,width:160,height:160};\n"
    "  const horizon=opening.y+opening.height*(svg.dataset.door==='1'?0.50:0.67);\n"
    "  const left=opening.x,right=left+opening.width;\n"
    "  const center=left+opening.width/2;\n"
    "  const x=center+Math.tan(angle*RAD)*opening.width*0.52;\n"
    "  const y=horizon-(Math.max(0,pos.altitude)/Math.max(1,pos.maximumAltitude))*(horizon-opening.y);\n"
    "  const visible=pos.altitude>= -0.833&&Math.abs(angle)<89&&pos.maximumAltitude>0&&x>left-7&&x<right+7;\n"
    "  element.style.display=visible?'':'none';\n"
    "  if(!visible)return;\n"
    "  const halo=document.getElementById('sunhalo-'+id),core=document.getElementById('suncore-'+id);\n"
    "  if(halo){halo.setAttribute('cx',x.toFixed(2));halo.setAttribute('cy',y.toFixed(2));}\n"
    "  if(core){core.setAttribute('cx',x.toFixed(2));core.setAttribute('cy',y.toFixed(2));\n"
    "    core.setAttribute('fill',pos.altitude<7?'#ff9b35':'#fff053');}\n"
    "}\n"
    "function draw(i,v){\n"
    "  const svg=document.querySelector('svg.shutter-window[data-drive=\"'+i+'\"]');\n"
    "  if(!svg)return;\n"
    "  const n=+svg.dataset.count,h=+svg.dataset.pitch,full=+svg.dataset.innerheight,top=43;\n"
    "  const phase=clamp((v-80)/20);\n"
    "  const travel=v<=1?Math.max(0,v)*h*0.5:v<70?(0.5+(v-1)*(n-0.5)/69)*h:n*h;\n"
    "  svg.querySelectorAll('.window-slat').forEach(el=>{\n"
    "    const j=+el.dataset.index,base=+el.dataset.base;\n"
    "    let y,visible=true;\n"
    "    if(v<70){y=top+travel-(n-j)*h;visible=y+h>top&&y<top+full;}\n"
    "    else if(v<80){y=top+j*h;}\n"
    "    else{\n"
    "      let downshift=0;\n"
    "      /* Contact propagates mechanically from bottom to top.\n"
    "         One gap finishes closing before the next, upper gap starts. */\n"
    "      for(let k=Math.max(0,j);k<n-1;k++)\n"
    "        downshift+=2.4*clamp(phase*(n-1)-(n-2-k));\n"
    "      y=top+j*h+downshift;\n"
    "      visible=y+h>top&&y<top+full;\n"
    "    }\n"
    "    if(j<0&&v<80)visible=false;\n"
    "    el.style.display=visible?'':'none';\n"
    "    el.setAttribute('transform','translate(0 '+(y-base).toFixed(3)+')');\n"
    "  });\n"
    "}\n"
    "async function poll(){\n"
    "  try{\n"
    "    const response=await fetch('/SmiStatus',{cache:'no-store'});\n"
    "    if(!response.ok)return;\n"
    "    const data=await response.json();\n"
    "    data.positions.forEach((v,i)=>{\n"
    "      if(v===null)return;\n"
    "      const label=document.getElementById('pos-'+i);\n"
    "      if(label)label.textContent=v;\n"
    "      draw(i,v);\n"
    "    });\n"
    "  }catch(e){}\n"
    "}\n"
    "function updateSun(){\n"
    "  const now=new Date();\n"
    "  document.querySelectorAll('svg.shutter-window').forEach(svg=>sunForWindow(svg,now));\n"
    "}\n"
    "poll();updateSun();\n"
    "setInterval(poll,600);\n"
    "setInterval(updateSun,60000);\n"
    "})();\n"
    "</script>\n";
}
