#pragma once

#include <array>
#include <string_view>

namespace daw::dsp
{
struct TableFormula { std::string_view name, formula; };

/** Built-in wavetables that are written as formulas (see TableSource.h). They follow after those that
    FactoryTables.cpp makes itself. Projects save positions, so new ones may only be added at the end. */
inline constexpr std::array<TableFormula, 64> tableFormulas { {
    // Simple waves and ways between them
    { "Sine to saw",        "partials: 1/h^(9-8*x)" },
    { "Sine to square",     "partials: odd(h)/h^(5-4.6*x)" },
    { "Saw to square",      "partials: (1-x*(1-odd(h)))/h" },
    { "Triangle to saw",    "wave: mix(tri(p), saw(p), x)" },
    { "Leaning triangle",   "wave: min(p/(.5-.49*x), (1-p)/(.5+.49*x))*2-1" },
    { "Soft saw",           "partials: 1/h/(1+(h/(1.5+60*x^2))^4)" },
    { "Resonant saw",       "partials: 1/h/(1+(h/(2+40*x^2))^6) + .5*bump(h, 2+40*x^2, .6+x)" },
    { "Resonant square",    "partials: odd(h)*(1/h/(1+(h/(3+40*x^2))^6) + .4*bump(h, 3+40*x^2, 1+x))" },
    { "Two saws",           "partials: abs(sin(pi*h*(.5+.46*x)))/h + bump(h, 1, .1)*.3" },
    { "Saw and octave",     "partials: (1+3*x*every(h, 2))/h" },
    { "Octave stack",       "partials: every(h, 1)*.6/h + x*every(h, 4)*3/h" },
    { "Thin pulse",         "wave: pulse(p, .12-.07*x)" },
    // Sync and folding
    { "Sync sine",          "wave: sine(p*(1+7*x))" },
    { "Sync square",        "wave: pulse(p*(1+7*x), .5)" },
    { "Sync soft",          "wave: sine(p*(1+11*x))*(1-p)^.7" },
    { "Sync triangle",      "wave: tri(p*(1+5*x))*(.4+.6*sine(p/2))" },
    { "Fold triangle",      "wave: tri((1+5*x)*tri(p)/4)" },
    { "Fold uneven",        "wave: sin((1+7*x)*sine(p)+1.4*x)" },
    { "Fold pair",          "wave: sin((1+5*x)*(sine(p)+.5*sine(2*p)))" },
    { "Clipped sine",       "wave: tanh((1+24*x)*sine(p))" },
    { "Clipped pair",       "wave: tanh((1+12*x)*(sine(p)+.9*sine(5*p+.2*x)))" },
    // One wave moving the phase of another
    { "FM soft",            "wave: sine(p+.8*x*sine(p))" },
    { "FM hollow",          "wave: sine(p+.4*x*sine(2*p))" },
    { "FM reed",            "wave: sine(p+.3*x*sine(3*p))" },
    { "FM tine",            "wave: sine(p+.12*x*sine(14*p))+.25*sine(p*2)" },
    { "FM glassy",          "wave: sine(p+.35*x*sine(9*p))" },
    { "FM metal",           "wave: sine(p+.5*x*sine(5*p+.4*sine(3*p)))" },
    { "FM brass",           "wave: sine(p+.4*x*sine(p)+.35*x*sine(3*p))" },
    { "FM noisy",           "wave: sine(p+x*sine(7*p+x*sine(11*p)))" },
    // Organs, keys and strings
    { "Soft organ",         "partials: bump(h,1,.1)+.7*x*bump(h,2,.1)+.5*x*bump(h,3,.1)+.35*x^2*bump(h,4,.1)+.2*x^2*bump(h,6,.1)+.15*x^3*bump(h,8,.1)" },
    { "Pipe organ",         "partials: bump(fract(log2(h)+.5),.5,.004)/h^(1.3-1.1*x)" },
    { "Reed organ",         "partials: exp(-h/(3+22*x))*(.35+odd(h))/h^.4" },
    { "Theater organ",      "partials: (bump(h,1,.1)+bump(h,3,.1)*.8+x*(bump(h,5,.1)+bump(h,8,.1)+bump(h,10,.1)*.7+bump(h,16,.1)*.5))" },
    { "Electric reed",      "wave: tanh(3*sine(p)+2.4*x)+.6*x*sine(4*p)" },
    { "Muted keys",         "partials: abs(sin(pi*h*(.11+.09*x)))/h^1.4" },
    { "Clavinet",           "partials: abs(sin(pi*h*(.09+.16*x)))/h^.7*(1-.6*bump(h,9,3))" },
    { "Plucked string",     "partials: abs(sin(pi*h*(.08+.42*x)))/h" },
    { "Harpsichord",        "partials: abs(sin(pi*h*.13))/h^(1.2-.8*x)*(1+bump(h,24,8))" },
    { "Piano string",       "partials: abs(sin(pi*h*.12))/h^(2.6-1.4*x)*(.7+.6*rand(h))" },
    { "Bowed string",       "partials: (.25+bump(h*110,300,90)+bump(h*110,1100+400*x,260)+.8*bump(h*110,2700,500))/h^(1.1-.3*x)" },
    // Voices and winds
    { "Choir",              "partials: (bump(h*110,650-300*x,80)+.6*bump(h*110,1080-260*x,90)+.22*bump(h*110,2650,130)+.1*bump(h*110,3300,180)+.012)/h^.4" },
    { "Choir high",         "partials: (bump(h*220,800-420*x,100)+.4*bump(h*220,1150+1500*x,140)+.25*bump(h*220,2900,220)+.015)/h^.3" },
    { "Talking",            "partials: (bump(h*110,450+350*sine(x),80)+.7*bump(h*110,1500+800*sine(2*x),120)+.3*bump(h*110,2700+300*sine(3*x),160)+.02)/h^.5" },
    { "Throat",             "partials: (.6*bump(h,1,.1)+bump(h,6+18*x,.7)+.4*bump(h,2*(6+18*x),1.2)+.05/h)" },
    { "Nasal",              "partials: (bump(h*110,1000+500*x,160)+.6*bump(h*110,2400+400*x,240)+.06)/h^.2" },
    { "Brass",              "partials: 1/h^.4/(1+(h/(1.5+16*x))^3)*(.5+bump(h,5,4))" },
    { "Horn",               "partials: exp(-h/(1+2.5*x))*(1+.5*bump(h,3,1))" },
    { "Clarinet",           "partials: (odd(h)+.12+.2*x*(1-odd(h)))/h^(1.9-.9*x)" },
    { "Oboe",               "partials: (.2+bump(h*110,1300,350)+.7*bump(h*110,3000,500))/h^(.8-.5*x)" },
    { "Flute",              "partials: bump(h,1,.1)+.05*bump(h,2,.1)+.4*x*bump(h,3,.1)+.12*x*bump(h,5,.1)+.04*x*bump(h,7,.1)+.01*x/h" },
    { "Bottle",             "wave: sine(p)^3+.7*x*sine(5*p)+.3*x^2*sine(9*p)" },
    // Growls and basses
    { "Growl vowel",        "partials: (.7*bump(h,1,.1)+bump(h,3+14*x,1.2)+.8*bump(h,9+22*x,2)+.15)/h^.6" },
    { "Growl tear",         "wave: tanh(4*sine(p+.4*x*sine(2*p)))*(1-.6*x*abs(sine(4*p)))" },
    { "Growl metal",        "wave: tanh(2.5*sine(p)+2*x*sine(6*p+.3*sine(p)))" },
    { "Snarl",              "wave: saw(p+.12*x*sine(4*p))*(1-.5*x)+.5*x*pulse(3*p, .3)" },
    { "Rubber",             "wave: sine(p+.6*x*tri(2*p))*(1+2*x*sine(p/2))+.35*x*sine(7*p)+.2*sine(4*p)" },
    { "Broken speaker",     "wave: max(-.6+.5*x, min(.8, 1.5*sine(p)))+.15*x*saw(6*p)" },
    // Bells, digital and strange
    { "Bell",               "partials: bump(h,1,.1)+.6*bump(h,3+x,.35)+.5*bump(h,6+2*x,.35)+.35*bump(h,11+3*x,.4)+.2*bump(h,17+5*x,.5)" },
    { "Bar",                "partials: bump(h,1,.1)+.5*x*bump(h,4,.1)+.4*x*bump(h,10,.1)+.25*x^2*bump(h,18,.1)" },
    { "Console",            "wave: pulse(p, .5-.125*floor(x*3.01))" },
    { "Console triangle",   "wave: round(tri(p)*(8-6*x))/(8-6*x)" },
    { "Coarse saw",         "wave: 1-2*floor(p*(12-9*x))/(12-9*x)" },
    { "Random partials",    "partials: mix(rand(h), rand(h+5000), x)^3/h^.5+bump(h,1,.1)*.5" },
    { "Bright air",         "partials: bump(h,1,.1)*.8+x*step(12, h)*rand(h)^4/h^.3" }
} };
}
