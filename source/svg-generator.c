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
        "<rect width=\"300\" height=\"340\" fill=\"#e8e8e5\"/>"
        "<rect class=\"window-sky\" x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"url(#skygrad-%d)\"/>",
        id,count,pitch,innerH,drive[id].direction,siteLatitude,siteLongitude,isDoor,
        id,innerX,top,innerW,innerH,id,id,id,id,id,innerX,top,innerW,innerH,id) != 0) return -1;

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

    /* Frame goes on top; the moving slats disappear behind its upper edge. */
    if (svg_add(dst,cap,&used,
        "<path d=\"M %.3f %.3f h %.3f v %.3f h -%.3f Z "
        "M %.3f %.3f v %.3f h %.3f v -%.3f Z\" "
        "fill=\"#904a06\" fill-rule=\"evenodd\"/>",
        outerX, top-frame, outerW, innerH+2*frame,outerW,
        innerX,top,innerH,innerW,innerH) != 0) return -1;

    if (wings == 2) {
        double midX = innerX + (innerW-frame)/2.0;
        if (svg_add(dst,cap,&used,
           "<rect x=\"%.3f\" y=\"%.3f\" width=\"%.3f\" height=\"%.3f\" fill=\"#904a06\"/>",
           midX,top,frame,innerH) != 0) return -1;
    }
    if (svg_add(dst,cap,&used,"</svg>") != 0) return -1;
    return (int)used;
}
