/*
 * MUSIC READER
 * Copyright (C) 2021-2026 Adam Williams <broadcast at earthling dot net>
 * 
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 * 
 */



// notation capture


#include "capture.h"
#include "capturemenu.h"
#include "mwindow.h"
#include "readermenu.h"
#include "readertheme.h"
#include "score.h"
#include <stdint.h>
#include <string.h>

// cursor position
int current_staff = 0; // number of staff or -1 if all
int capture_page = 0; // page being shown in capture mode
double selection_start = 3;  // beat
double selection_end = 3;
int selection_line = 0;
int cursor_x1 = 0;
int cursor_x2 = 0;
//int current_key = KEY_F;
int current_score_page = 0;
char score_path[BCTEXTLEN] = { 0 };
int score_changed = 0;


// Positions in a major scale are set to 1.
// Shift right by the number of the key
const int major_scale[] =
{
//  C  C# D  D# E  F  F# G  G# A  A# B
    1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1
};

// offset in the staff of each key, relative to middle C
const int key_to_staff[] =
{
    0, // KEY_C 
    1, // KEY_DF
    1, // KEY_D 
    2, // KEY_EF
    2, // KEY_E 
    3, // KEY_F 
    3, // KEY_FS
    4, // KEY_G 
    5, // KEY_AF
    5, // KEY_A 
    6, // KEY_BF
    6  // KEY_B
};

// 1 for keys indicated by flat accidentals
int key_is_flat[] = 
{
    0, // KEY_C
    1, // KEY_DF
    0, // KEY_D
    1, // KEY_EF
    0, // KEY_E
    1, // KEY_F
    0, // KEY_FS
    0, // KEY_G
    1, // KEY_AF
    0, // KEY_A
    1, // KEY_BF
    0  // KEY_B
};

// 1 for each note which is flattened or sharpened
uint32_t keysigs[] =
{
//    CDEFGAB
    0b0000000, // KEY_C
    0b0110111, // KEY_DF
    0b1001000, // KEY_D
    0b0010011, // KEY_EF
    0b1101100, // KEY_E
    0b0000001, // KEY_F
    0b1111110, // KEY_FS
    0b0001000, // KEY_G
    0b0110011, // KEY_AF
    0b1001100, // KEY_A
    0b0010001, // KEY_BF
    0b1101110  // KEY_B
};





CaptureUndo::CaptureUndo()
{
    score = new Score;
}

CaptureUndo::~CaptureUndo()
{
    delete score;
}


void CaptureUndo::setup()
{
    this->capture_page = ::capture_page;
    this->current_staff = ::current_staff;
    this->selection_start = ::selection_start;
    this->selection_end = ::selection_end;
    this->score_changed = ::score_changed;
    score->copy_from(Score::instance);
}






Capture* Capture::instance = 0;

Capture::Capture()
{
    reset_undo();
}


void Capture::reset_undo()
{
    current_undo = 0;
    total_undos = 0;
}


// called from MenuWindow
void Capture::do_capture()
{
    Reader::mode = CAPTURE_MODE;
    MWindow::instance->current_operation = IDLE;
    MenuWindow::instance->hide_windows(0);
    CaptureMenu::instance->show();
    draw_score();
}

void Capture::create_objects()
{
    mwindow = MWindow::instance;
    theme = mwindow->theme;

    for(int i = 0; i < CAPTURE_UNDOS; i++)
    {
        undo_before[i] = new CaptureUndo();
        undo_after[i] = new CaptureUndo();
    }

    quarter = new BC_Pixmap(mwindow, theme->new_image("quarter.png"), PIXMAP_ALPHA);
    grace = new BC_Pixmap(mwindow, theme->new_image("grace.png"), PIXMAP_ALPHA);
    accent = new BC_Pixmap(mwindow, theme->new_image("accent.png"), PIXMAP_ALPHA);
    sharp = new BC_Pixmap(mwindow, theme->new_image("sharp.png"), PIXMAP_ALPHA);
    flat = new BC_Pixmap(mwindow, theme->new_image("flat.png"), PIXMAP_ALPHA);
    natural = new BC_Pixmap(mwindow, theme->new_image("natural.png"), PIXMAP_ALPHA);
    ledger = new BC_Pixmap(mwindow, theme->new_image("ledger.png"), PIXMAP_ALPHA);
    treble = new BC_Pixmap(mwindow, theme->new_image("treble.png"), PIXMAP_ALPHA);
    bass = new BC_Pixmap(mwindow, theme->new_image("bass.png"), PIXMAP_ALPHA);
    octave = new BC_Pixmap(mwindow, theme->new_image("8va.png"), PIXMAP_ALPHA);
    start_8va = new BC_Pixmap(mwindow, theme->new_image("start_8va.png"), PIXMAP_ALPHA);
    end_8va = new BC_Pixmap(mwindow, theme->new_image("end_8va.png"), PIXMAP_ALPHA);
    rest = new BC_Pixmap(mwindow, theme->new_image("qrest2.png"), PIXMAP_ALPHA);
}

// always centered around X=0
void Capture::process_group(Staff *staff, 
    Group *group, 
    Line *line)
{
    group->images.remove_all_objects();

    int note_w = quarter->get_w();
    int note_h = quarter->get_h();
    int ledger_w = ledger->get_w();
    switch(group->type)
    {
        case IS_CLEFF:
        {
            staff->current_cleff = group->cleff;
            staff->current_cleff_obj = group;
            if(staff->current_cleff == TREBLE)
                group->images.append(new DrawObject(-treble->get_w() / 2,
                    LINE_SPACING * 2 - treble->get_h() / 2,
                    treble));
            else
                group->images.append(new DrawObject(-bass->get_w() / 2,
                    LINE_SPACING * 2 - bass->get_h() / 2,
                    bass));
            group->advance = BEAT_PAD;
            break;
        }

        case IS_KEY:
        {
            BC_Pixmap *pixmap;
            staff->current_key = group;
            int current_key = group->key;
// reset the accidental table
//                 int accidental;
//                 if(key_is_flat[current_key])
//                     accidental = FLAT;
//                 else
//                     accidental = SHARP;
//                 for(int i = 0; i < MAJOR_SCALE; i++)
//                 {
//                     if(keysigs[current_key] & (0b1000000 >> i))
//                         accidentals[i] = accidental;
//                     else
//                         accidentals[i] = NO_ACCIDENTAL;
//                 }

            if(key_is_flat[current_key])
            {
                int y = -flat->get_h() * 2 / 3 + 1;
                int x = 0;

// order to draw the flats in the key signature
                int flat_order[] = 
                {
                //    CDEFGAB, pixels from top of staff
                    0b0000001, LINE_SPACING * 2,     
                    0b0010000, LINE_SPACING / 2,     
                    0b0000010, LINE_SPACING * 5 / 2, 
                    0b0100000, LINE_SPACING * 1,     
                    0b0000100, LINE_SPACING * 3,     
                    0b1000000, LINE_SPACING * 3 / 2, 
                };






                for(int j = 0; 
                    j < sizeof(flat_order) / sizeof(int); 
                    j += 2)
                {
                    if(keysigs[current_key] & flat_order[j])
                    {
                        int y2 = y + flat_order[j + 1];
                        if(staff->current_cleff == BASS)
                            y2 += LINE_SPACING;
                        group->images.append(new DrawObject(x,
                            y2,
                            flat));
                        x += flat->get_w();
                    }
                }
            }
            else
            {
                int y = -sharp->get_h() / 2;
                int x = 0;

// order to draw the sharps in the key signature
                int sharp_order[] =
                {
                //    CDEFGAB, pixels from top of staff
                    0b0001000, 0,                    
                    0b1000000, LINE_SPACING * 3 / 2, 
                    0b0000100, -LINE_SPACING / 2,    
                    0b0100000, LINE_SPACING,         
                    0b0000010, LINE_SPACING * 5 / 2, 
                    0b0010000, LINE_SPACING / 2,     
                };






                for(int j = 0; 
                    j < sizeof(sharp_order) / sizeof(int); 
                    j += 2)
                {
                    if(keysigs[current_key] & sharp_order[j])
                    {
                        int y2 = y + sharp_order[j + 1];
                        if(staff->current_cleff == BASS)
                            y2 += LINE_SPACING;
                        group->images.append(new DrawObject(x,
                            y2,
                            sharp));
                        x += sharp->get_w();
                    }
                }
            }
            group->advance = BEAT_PAD * 2;
            break;
        }

        case IS_BAR:
// reset accidental table
            for(int j = 0; j < MAJOR_SCALE; j++)
                staff->accidentals[j] = NO_ACCIDENTAL;
            group->advance = BEAT_PAD;
            group->images.append(new DrawObject(0,
                0,
                0));
            group->advance = BEAT_PAD;
            break;

        case IS_OCTAVE:
        {
// the default y position
            int y;
            if(group->octave < 0)
                y = LINE_SPACING * 4;
            else
                y = -octave->get_h();
// must update coords after laying all the notes out
            DrawObject *dobject;
            group->images.append(dobject = new DrawObject(
                -octave->get_w() / 2,
                y,
                octave));
            group->advance = BEAT_PAD;
// create the 1st temporary for the 8va
            Group *new_8va = new Group;
            line->temp_8vas.append(new_8va);
            new_8va->copy_from(group);
            new_8va->orig_group = group;
            staff->current_8va = group;
// printf("MWindow::process_group %d line=%p current_8va=%p\n", 
// __LINE__,
// line,
// staff->current_8va);
            break;
        }

        case IS_REST:
            group->images.append(new DrawObject(-rest->get_w() / 2,
                LINE_SPACING * 2 - rest->get_h() / 2,
                rest));
            group->advance = BEAT_PAD;
            break;

        case IS_CHORD:
        default:
        {
            int have_8va_marker = 0;
            int current_key = KEY_C;
            if(staff->current_key) current_key = staff->current_key->key;
            for(int j = 0; j < group->notes.size(); j++)
            {
                Note *note = group->notes.get(j);

// compute the current octave
                int octave = (note->pitch - MIN_C) / OCTAVE;
// compute the position in the current octave
                int scale_position2 = ((note->pitch - MIN_C) % OCTAVE);
// convert the MIDI code to a position & octave in the current scale
                int scale_position = scale_position2 - current_key;
//printf("MWindow::process_group %d scale_position=%d scale_position2=%d octave=%d\n", 
//__LINE__, scale_position, scale_position2, octave);

                while(scale_position < 0)
                {
                    scale_position += OCTAVE;
                    octave--;
                }
//printf("MWindow::process_group %d scale_position=%d octave=%d\n", 
//__LINE__, scale_position, octave);


// shift for 8va
                if(staff->current_8va &&
                    staff->current_8va->time + staff->current_8va->length > group->time)
                {
                    have_8va_marker = 1;
                    octave -= staff->current_8va->octave;
                }

// compute the accidental
                int need_accidental = 0;
// user defined accidental
                if(note->accidental)
                {
                    need_accidental = note->accidental;
// adjust scale position based on the reverse accidental to obtain the
// same pitch
                    switch(note->accidental)
                    {
                        case SHARP:
                            scale_position--;
                            break;
                        case FLAT:
                            scale_position++;
                            break;
                    }

                    if(scale_position < 0)
                    {
                        octave--;
                        scale_position += OCTAVE;
                    }
                    else
                    if(scale_position >= OCTAVE)
                    {
                        octave++;
                        scale_position -= OCTAVE;
                    }
                }
                else
// auto accidental
                if(!major_scale[scale_position])
                {
//printf("MWindow::process_group %d\n", __LINE__);
// not on the major scale
                    if(!key_is_flat[current_key])
                    {
// add a sharp to get on a major note
                        scale_position--;
                        scale_position2--;
                        if(scale_position < 0)
                        {
                            octave--;
                            scale_position += OCTAVE;
                        }
                        if(scale_position2 < 0)
                            scale_position2 += OCTAVE;

// add the necessary accidental to shift 1/2 tone up
                        if(major_scale[scale_position2])
                            need_accidental = SHARP;
                        else
                            need_accidental = NATURAL;
                    }
                    else
                    {
//printf("MWindow::process_group %d scale_position=%d scale_position2=%d\n", 
//__LINE__, scale_position, scale_position2);
// add a flat to get on a major posmajor_scaleition
                        scale_position++;
                        scale_position2++;
                        if(scale_position >= OCTAVE)
                        {
                            octave++;
                            scale_position -= OCTAVE;
                        }
                        if(scale_position2 >= OCTAVE)
                            scale_position2 -= OCTAVE;
// add the necessary accidental to shift 1/2 tone down
                        if(major_scale[scale_position2])
                            need_accidental = FLAT;
                        else
                            need_accidental = NATURAL;
                    }
                }

// position in the major scale of the current key
                int major_scale_position = 0;
                for(int k = 0; k < scale_position; k++)
                    if(major_scale[k]) major_scale_position++;
// position in the C MAJ scale
                int cmaj_position = key_to_staff[current_key] + 
                    major_scale_position;
// position in the staff is the current octave start + C MAJ scale position
                int staff_position = cmaj_position +
                    (octave - MIDDLE_OCTAVE) * MAJOR_SCALE;
//printf("MWindow::process_group %d pitch=%d scale_position=%d major_scale_position=%d cmaj_position=%d staff_position=%d\n", 
//__LINE__, note->pitch, scale_position, major_scale_position, cmaj_position, staff_position);

// convert to the position in the accidental table
                cmaj_position %= MAJOR_SCALE;

// hide accidentals which have already been drawn
//                    if(need_accidental == accidentals[cmaj_position])
//                        need_accidental = 0;
//                    else
// update table of accidentals
                if(need_accidental != staff->accidentals[cmaj_position])
                {
//printf("MWindow::process_group %d accidentals[cmaj_position]=%d need_accidental=%d\n", 
//__LINE__, accidentals[cmaj_position], need_accidental);
                    staff->accidentals[cmaj_position] = need_accidental;
// cancel an accidental based on the position in the current scale
                    if(need_accidental == NO_ACCIDENTAL)
                    {
// key signature has an accidental
                        if(keysigs[current_key] & (0b1000000 >> cmaj_position))
                        {
                            if(key_is_flat[current_key])
                                need_accidental = FLAT;
                            else
                                need_accidental = SHARP;
                        }
                        else
// key signature has no accidental
                        {
                            need_accidental = NATURAL;
                        }
                    }
                }

// Y coordinate of the note
                int x = 0;
                int center_y;
                
                if(staff->current_cleff == TREBLE)
                    center_y = LINE_SPACING * 5 - 
                        staff_position * LINE_SPACING / 2;
                else
                    center_y = -LINE_SPACING - 
                        staff_position * LINE_SPACING / 2;


                int y = center_y - quarter->get_h() / 2;

// check for overlap
                for(int k = 0; k < group->images.size(); k++)
                {
                    DrawObject *object = group->images.get(k);
                    if(object->pixmap == quarter &&
                        x < object->x + quarter->get_w() && 
                        x + quarter->get_w() > object->x &&
                        y + quarter->get_h() > object->y)
                    {
// printf("MWindow::process_group %d %d %d %d\n",
// __LINE__, y + quarter->get_h(), object->y, object->x + quarter->get_w());
                        x = object->x + quarter->get_w();
                        break;
                    }
                }

// printf("Capture::process_group %d x=%d y=%d group=%p group_n=%d note=%p\n", 
// __LINE__, x, y, group, staff->groups.number_of(group), note);
// the quarter note
                DrawObject *object = group->images.append(new DrawObject(x, y, quarter));
                object->note = note;

// ledger lines above staff
                if(center_y <= -LINE_SPACING)
                {
                    for(int k = LINE_SPACING; k >= y; k -= LINE_SPACING)
                    {
                        group->images.append(new DrawObject(x + note_w / 2 - ledger_w / 2,
                            k,
                            ledger));
                    }
                }
                else
// ledger lines below staff
                if(center_y > LINE_SPACING * 4)
                {
//printf("MWindow::process_group %d y=%d %d\n", __LINE__, y, y1 + LINE_SPACING * 4);
                    for(int k = LINE_SPACING * 5; k <= center_y; k += LINE_SPACING)
                    {
//printf("MWindow::process_group %d k=%d\n", __LINE__, k);
                        group->images.append(new DrawObject(x + note_w / 2 - ledger_w / 2,
                            k,
                            ledger));
                    }
                }

// draw object for accidental
                DrawObject *accidental = 0;
                if(need_accidental == FLAT)
                    accidental = new DrawObject(-flat->get_w(),
                        center_y - flat->get_h() * 2 / 3,
                        flat);
                else
                if(need_accidental == SHARP)
                    accidental = new DrawObject(-sharp->get_w(),
                        center_y - sharp->get_h() / 2,
                        sharp);
                else
                if(need_accidental == NATURAL)
                    accidental = new DrawObject(-natural->get_w(),
                        center_y - natural->get_h() / 2,
                        natural);

                if(accidental) 
                {
// check for overlap
                    int done = 0;
                    while(!done)
                    {
                        done = 1;
                        int accidental_x1 = accidental->x;
                        int accidental_y1 = accidental->y;
                        int accidental_x2 = accidental->x + accidental->pixmap->get_w();
                        int accidental_y2 = accidental->y + accidental->pixmap->get_h();
                        for(int k = 0; k < group->images.size(); k++)
                        {
                            DrawObject *object = group->images.get(k);
                            if(object->is_accidental() &&
                                accidental_x2 > object->x &&
                                accidental_x1 < object->get_x2() &&
                                accidental_y2 > object->y &&
                                accidental_y1 < object->get_y2())
                            {
                                done = 0;
// shift right of overlapping object
                                accidental->x = object->get_x2();
                                break;
                            }
                        }
                    }

                    group->images.append(accidental);
                    accidental->note = note;
                }
            }

// shift all accidentals left of the notes
            int max_x = -0x7fffffff;
            for(int j = 0; j < group->images.size(); j++)
            {
                DrawObject *object = group->images.get(j);
                if(object->is_accidental() &&
                    object->get_x2() > max_x)
                    max_x = object->get_x2();
            }

            for(int j = 0; j < group->images.size(); j++)
            {
                DrawObject *object = group->images.get(j);
                if(object->is_accidental())
                    object->x -= max_x;
            }

// shift existing octave marker.  Separate pass
//             if(have_8va_marker)
//             {
//                 Group *temp_8va = line->get_temp_8va(staff->current_8va);
// printf("MWindow::process_group %d line=%p currrent_8va=%p temp_8va=%p\n", 
// __LINE__, line, staff->current_8va, temp_8va);
//                 DrawObject *octave_marker = temp_8va->images.get(0);
//                 for(int j = 0; j < group->images.size(); j++)
//                 {
//                     DrawObject *object = group->images.get(j);
//                     
//                     if(staff->current_8va->octave < 0)
//                     {
//                         int y2 = object->get_y2();
// printf("MWindow::process_group %d y2=%d octave_marker->y=%d\n", 
// __LINE__, y2, octave_marker->y);
//                         if(y2 > octave_marker->y)
//                         {
// printf("MWindow::process_group %d lowering 8va temp_8va=%p\n", 
// __LINE__, temp_8va);
//                             octave_marker->y = y2;
//                         }
//                     }
//                     else
//                     {
//                         int y1 = object->y;
//                         if(y1 < octave_marker->get_y2())
//                         {
// printf("MWindow::process_group %d raising 8va temp_8va=%p\n", 
// __LINE__, temp_8va);
//                             octave_marker->y = y1 - octave_marker->pixmap->get_h();
//                         }
//                     }
//                 }
//             }

// left justify all objects
//             int min_x = 0x7fffffff;
//             for(int j = 0; j < group->images.size(); j++)
//             {
//                 DrawObject *object = group->images.get(j);
//                 if(object->x < min_x)
//                     min_x = object->x;
//             }
//             for(int j = 0; j < group->images.size(); j++)
//             {
//                 DrawObject *object = group->images.get(j);
//                 object->x -= min_x;
//             }
            group->advance = BEAT_PAD;
            break;
        }
    }
}

void Capture::draw_group(Line *line, int y, Staff *staff, Group *group)
{
// set all the absolute coords for the images here
    if(line->page == capture_page)
    {
        for(int k = 0; k < group->images.size(); k++)
        {
            DrawObject *image = group->images.get(k);
            image->abs_x = image->x - line->x1 + line->x_pad;
            image->abs_y = image->y + y;
            if(image->pixmap)
                mwindow->draw_pixmap(image->pixmap,
                    image->abs_x,
                    image->abs_y);
        }
    }

    switch(group->type)
    {
        case IS_CLEFF:
// sweep up the current state
            staff->current_cleff = group->cleff;
            staff->current_cleff_obj = group;
            break;
        case IS_KEY:
            staff->current_key = group;
            break;
        case IS_OCTAVE:
        {
// draw octave line
            staff->current_8va = group->orig_group;
            if(line->page == capture_page &&
                group->orig_group)
            {
                DrawObject *image = group->images.get(0);
// only orig_group x2 is updated
                int image_x2 = group->orig_group->images.get(0)->x2;
                int y2 = image->y + y + image->pixmap->get_h() / 2;
                int x1 = image->x - line->x1 + line->x_pad + image->pixmap->get_w();
                int x2 = image_x2 - line->x1 + line->x_pad;

//printf("Capture::draw_group %d orig_group=%p x1=%d x2=%d y2=%d\n", 
//__LINE__, group->orig_group, x1, x2, y2);
                draw_8va_line(group, x1, x2, y2);
            }
            break;
        }
        case IS_BAR:
// draw bar across all the staves for 1st staff
// draw bar across 1 staff for the later staves, for debugging
            if(line->page == capture_page)
            {
                if(staff == Score::instance->staves.get(0))
                {
                    DrawObject *image = group->images.get(0);
                    int last = Score::instance->staves.size() - 1;
                    
                    image->w = BEAT_PAD;
                    image->h = line->y1(last) + LINE_SPACING * 4 - 
                        image->abs_y;
                    mwindow->BC_Window::draw_line(image->abs_x, 
                        image->abs_y,
                        image->abs_x,
                        image->h + image->abs_y);
                }
                else
                {
                    DrawObject *image = group->images.get(0);
                    image->w = BEAT_PAD;
                    image->h = LINE_SPACING * 4;
                    mwindow->BC_Window::draw_line(image->abs_x, 
                        image->abs_y,
                        image->abs_x,
                        image->h + image->abs_y);
                }
            }
            break;
    }
}

void Capture::draw_8va_line(Group *group, int x1, int x2, int y2)
{
    int direction = -1;
    if(group->octave > 0) direction = 1;
    mwindow->set_line_dashes(2);
    mwindow->set_line_width(2);
    mwindow->BC_Window::draw_line(
        x1,
        y2,
        x2,
        y2);
    mwindow->BC_Window::draw_line(
        x2,
        y2,
        x2,
        y2 + 5 * direction);
    mwindow->set_line_dashes(0);
    mwindow->set_line_width(1);
}


void Capture::draw_score(int do_flash, int do_lock)
{
    Score *score = Score::instance;
    int margin = 5;
    int staves = score->staves.size();
    char temp[BCTEXTLEN];
    
    mwindow->cursor_visible = 0;
// reset the temporaries
// TODO: delete all the images
    score->beats.remove_all_objects();
    score->lines.remove_all_objects();
    for(int i = 0; i < staves; i++)
    {
        Staff *staff = score->staves.get(i);
        staff->reset(1);
    }
// 1st beat
    score->beats.append(new Beat(0, 0));

    if(do_lock) mwindow->lock_window();
// finale background color
    mwindow->set_color(0xfdfcf5);
    mwindow->draw_box(0, 0, mwindow->root_w, mwindow->root_h, 0);
    mwindow->set_color(BLACK);

// draw the title
    if(score_path[0] == 0)
        sprintf(temp, "Untitled");
    else
        strcpy(temp, score_path);
    mwindow->set_font(SMALLFONT);
    mwindow->draw_text(margin, 
        margin + mwindow->get_text_ascent(SMALLFONT), temp);




// pass 1: determine the extents
    double current_time = 0;
    double prev_time = 0;

// current position relative to the infinitely wide line
    int x = 0;
    int prev_x = x;
// extents of the line
    int x1 = margin;
    int x2 = mwindow->root_w - margin;
// available pixels in the current line
    int line_w = x2 - x1;
// advance the cursor 1 line
    int dangling_cursor = 0;
    Line *line = 0;
    int new_line = 1;


    cursor_x1 = cursor_x2 = -1;

// advance through all the staves at the same time
// until we hit the end of the score
    while(1)
    {
        double next_time = 0x7fffffff;
        int got_next = 0;

        if(new_line)
        {
//printf("Capture::draw_score %d new line line=%d\n", __LINE__, score->lines.size());
            new_line = 0;
// adjust the start & end of the line after line 1
            int cleff_w = 0;
            int key_w = 0;
            if(score->lines.size() > 0)
            {
                x1 = margin;
                x2 = mwindow->root_w - margin;

                for(int i = 0; i < staves; i++)
                {
                    Staff *staff = score->staves.get(i);
                    if(staff->current_cleff_obj && 
                        staff->current_cleff_obj->get_w() > cleff_w)
                        cleff_w = staff->current_cleff_obj->get_w() + 
                            staff->current_cleff_obj->advance;
                    if(staff->current_key &&
                        staff->current_key->get_w() > key_w)
                        key_w = staff->current_key->get_w() + 
                            staff->current_key->advance;
                }
                line_w = x2 - x1 - cleff_w - key_w;
            }

// assume the previous beat was moved to the next line.  Use its X & time.
            line = score->lines.append(new Line(
                prev_time, 
                prev_x, 
                BEAT_PAD + cleff_w + key_w,
                score->staves.size()));
// advance the cursor 1 line so it isn't after the end of a line
            if(dangling_cursor)
            {
                selection_line = score->lines.size() - 1;
                dangling_cursor = 0;
            }

// Extend the current 8va's
            for(int i = 0; i < staves; i++)
            {
                Staff *staff = score->staves.get(i);
//printf("Capture::draw_score %d line=%p staff->current_8va=%p\n", 
//__LINE__, line, staff->current_8va);
                if(staff->current_8va)
                {
                    DrawObject *image = staff->current_8va->images.get(0);
// 8va extends past start of current line
                    if(image->x2 > line->x1)
                    {
// create a new temp in the current line to store new coordinates
                        Group *new_8va = new Group;
                        line->temp_8vas.append(new_8va);
                        new_8va->copy_from(staff->current_8va);
                        new_8va->orig_group = staff->current_8va;
//printf("Capture::draw_score %d line=%d staff->current_8va=%p temp_8va=%p\n", 
//__LINE__, score->lines.size() - 1, staff->current_8va, new_8va);
                    }
                }
            }

// printf("MWindow::draw_score %d lines=%d current_time=%f\n",
// __LINE__, score->lines.size(), current_time);
        }

// draw all the objects at the current time
        for(int i = 0; i < score->staves.size(); i++)
        {
            Staff *staff = score->staves.get(i);
            staff->beat_start = staff->beat_end;
            for(int j = staff->beat_start; j < staff->groups.size(); j++)
            {
                Group *group = staff->groups.get(j);
                if(group->time == current_time)
                {
// draw it
                    process_group(staff, group, line);
                    staff->beat_end = j + 1;
                }
                else
// future beat
                if(group->time > current_time &&
                    next_time > group->time)
                {
                    next_time = group->time;
                    got_next = 1;
                }
            }
        }

// get X extents of the beat
        int min_x = 0x7fffffff;
        int max_x = 0;
        int max_pad = 0;
        for(int i = 0; i < score->staves.size(); i++)
        {
            Staff *staff = score->staves.get(i);
            for(int j = staff->beat_start; j < staff->beat_end; j++)
            {
                Group *group = staff->groups.get(j);
//if(group->type == IS_OCTAVE) printf("Capture::draw_score %d staff=%d new_8va=%p\n", 
//__LINE__, i, temp_8va);
                for(int k = 0; k < group->images.size(); k++)
                {
                    DrawObject *image = group->images.get(k);
                    if(image->x < min_x)
                        min_x = image->x;
                    if(image->get_x2() > max_x)
                        max_x = image->get_x2();
                }

                if(group->advance > max_pad) max_pad = group->advance;
            }
        }

        if(selection_start == selection_end &&
            current_time == selection_start)
        {
            cursor_x1 = x;
            cursor_x2 = x;
            selection_line = score->lines.size() - 1;
            dangling_cursor = 1;
//printf("Capture::draw_score %d x=%d\n", __LINE__, x);
        }
        score->beats.append(new Beat(current_time, x));

        for(int i = 0; i < score->staves.size(); i++)
        {
            Staff *staff = score->staves.get(i);
// left justify all X on the beat
            for(int j = staff->beat_start; j < staff->beat_end; j++)
            {
                Group *group = staff->groups.get(j);
                if(group->type == IS_OCTAVE)
                    group = line->get_temp_8va(group);
                if(group)
                {
                    for(int k = 0; k < group->images.size(); k++)
                    {
                        DrawObject *image = group->images.get(k);
                        image->x += x + (-min_x);
                    }
                }
            }

// update the orig octave markers
            if(staff->current_8va &&
                staff->current_8va->time + staff->current_8va->length > current_time)
            {
                DrawObject *image = staff->current_8va->images.get(0);
// Don't add BEAT_PAD here because it'll cause it to wrap
// Might have to base wrapping on the beat number instead of x2
                image->x2 = x + (max_x - min_x) + max_pad / 2;
                Group *temp_8va = line->get_temp_8va(staff->current_8va);
                if(temp_8va) temp_8va->images.get(0)->x2 = image->x2;
// printf("MWindow::draw_score %d x=%d max_x=%d min_x=%d max_pad=%d\n",
// __LINE__,
// x,
// max_x,
// min_x,
// max_pad);
            }
        }


// advance X
        prev_x = x;
        x += (max_x - min_x) + max_pad;

// if we hit the end of the line, end it before the current beat & 
// start a new line.  Helas, this won't update an extension of the 8va.
        if(x - line->x1 >= line_w || !got_next)
        {
//printf("MWindow::draw_score %d x=%d line->x1=%d line_w=%d current_time=%f\n",
//__LINE__, x, line->x1, line_w, current_time);
            line->end_time = current_time;
            new_line = 1;
        }
        else
        {
// cursor is not after the last beat on a line
            dangling_cursor = 0;
        }

// if we hit the end of the score, quit
        if(!got_next)
        {
// printf("MWindow::draw_score %d x=%d line->x1=%d line_w=%d current_time=%f\n",
// __LINE__, x, line->x1, line_w, current_time);
            current_time = score->max_beat();
            line->end_time = current_time;

//            if(line->start_time == line->end_time)
//                score->lines.remove_object();
            break;
        }

// advance the time to the next beat in all the staves
        prev_time = current_time;
        current_time = next_time;
    }


// pass 2: compute vertical line spacing after all the X positions are known
// start of current line
    int y1 = 0;
    for(int line_n = 0; line_n < score->lines.size(); line_n++)
    {
        line = score->lines.get(line_n);
        for(int i = 0; i < line->temp_8vas.size(); i++)
        {
            Group *temp_8va = line->temp_8vas.get(i);
            DrawObject *temp_image = temp_8va->images.get(0);
// inspect all the objects this temp_8va covers
            int staff_n = temp_8va->get_staff_n();
            if(staff_n >= 0)
            {
                Staff *staff = score->staves.get(staff_n);
                for(int group_n = 0; group_n < staff->groups.size(); group_n++)
                {
                    Group *group = staff->groups.get(group_n);
                    if(group->type == IS_CHORD &&
                        group->time >= temp_8va->time &&
                        group->time < temp_8va->time + temp_8va->length &&
                        group->time >= line->start_time &&
                        group->time < line->end_time)
                    {
                        for(int image_n = 0; image_n < group->images.size(); image_n++)
                        {
                            DrawObject *image = group->images.get(image_n);
// extend the 8va y extents
                            if(temp_8va->octave < 0)
                            {
                                int y2 = image->get_y2();
                                if(y2 > temp_image->y) temp_image->y = y2;
// extend the min/max y of the line here since 8va temps are not part of groups
                                y2 = temp_image->get_y2();
                                if(y2 > line->max_y(staff_n))
                                    line->max_y(staff_n) = y2;
                            }
                            else
                            {
                                int y1 = image->y;
                                if(y1 < temp_image->get_y2())
                                {
                                    temp_image->y = y1 - temp_image->pixmap->get_h();
// extend the min/max y of the line
                                    if(temp_image->y < line->min_y(staff_n))
                                    {
//printf("MWindow::draw_score %d line=%d min_y=%d\n", __LINE__, line_n, line->min_y(staff_n));
                                        line->min_y(staff_n) = temp_image->y;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

// extend the min/max y of the line, based on the chords
        for(int staff_n = 0; staff_n < staves; staff_n++)
        {
            Staff *staff = score->staves.get(staff_n);
            for(int group_n = 0; group_n < staff->groups.size(); group_n++)
            {
                Group *group = staff->groups.get(group_n);
                if(group->time >= line->start_time && group->time < line->end_time)
                {
                    for(int image_n = 0; image_n < group->images.size(); image_n++)
                    {
                        DrawObject *image = group->images.get(image_n);
                        if(image->y < line->min_y(staff_n))
                            line->min_y(staff_n) = image->y;
                        if(image->get_y2() > line->max_y(staff_n))
                            line->max_y(staff_n) = image->get_y2();
                    }
                }
            }
            
// get y of each staff
// compute space above line
            if(staff_n == 0)
            {
                int top = -line->min_y(staff_n);
                if(top > LINE_SPACING2) 
                    y1 += top - LINE_SPACING2;
                y1 += LINE_SPACING2;
            }
            else
            {
// gap between staves
                int gap = line->max_y(staff_n - 1) - 
                    CLEFF_SPACING + 
                    -line->min_y(staff_n);
                if(gap > CLEFF_SPACING)
                    y1 += gap - CLEFF_SPACING;
                y1 += CLEFF_SPACING;
            }

            line->y1(staff_n) = y1;

// gap below line
            if(staff_n >= staves - 1)
            {
//printf("MWindow::draw_score %d line=%d max_y=%d\n", 
//__LINE__, line_n, line->max_y(staff_n));
                if(line->max_y(staff_n) > LINE_SPACING2)
                    y1 += line->max_y(staff_n) - LINE_SPACING2;
                y1 += LINE_SPACING2;
            }
            else
            {
// min space between staves
                y1 += CLEFF_SPACING;
            }
        }
    }

    

// cursor after end of score
// printf("MWindow::draw_score %d cursor_x1=%d cursor_x2=%d\n",
// __LINE__, cursor_x1, cursor_x2);
    if(cursor_x1 < 0)
    {
        cursor_x1 = x;
        cursor_x2 = x;
//        selection_start = selection_end = prev_time;
        selection_line = score->lines.size() - 1;
    }
    if(cursor_x2 < cursor_x1 + 2) cursor_x2 += 2;
// end of score
    score->beats.append(new Beat(current_time, x));



// pass 3: paginate
    int drawing_page = 0;
// amount to subtract from the current line y
    int y_offset = 0;
    for(int line_n = 0; line_n < score->lines.size(); line_n++)
    {
        line = score->lines.get(line_n);
        int min_y = 0x7fffffff;
        int max_y = 0;

//        printf("Capture::draw_score %d line=%d y_offset=%d\n", 
//            __LINE__, line_n, y_offset);
        for(int i = 0; i < staves; i++)
        {
            int line_y1 = line->y1(i);
            int line_min = line->min_y(i);
            int line_max = line->max_y(i);
//            printf("    y1=%d min_y=%d max_y=%d\n", 
//                line_y1,
//                line_min,
//                line_max);
            if(line_y1 + line_min < min_y) min_y = line_y1 + line_min;
            if(line_y1 + line_max > max_y) max_y = line_y1 + line_max;
        }

// new page
//printf("Capture::draw_score %d drawing_page=%d max_y - y_offset=%d\n", 
//__LINE__, drawing_page, max_y - y_offset);
        if(max_y - y_offset > ROOT_H)
        {
// bottom extends below current page
            drawing_page++;
// shift top to top of page
            y_offset += min_y - y_offset;

            int top = -line->min_y(0);
            y_offset -= top;

// add space above 1st line
//             if(top > CLEFF_SPACING)
//                 y_offset -= top;
//             else
//                 y_offset -= CLEFF_SPACING;
        }

// shift the line
        for(int i = 0; i < staves; i++)
        {
            int line_y1 = line->y1(i);
            line->y1(i) = line_y1 - y_offset;
//            printf("    y1=%d\n", line->y1.get(i));
        }
        line->page = drawing_page;
//printf("Capture::draw_score %d drawing_page=%d max_y - y_offset=%d\n", 
//__LINE__, drawing_page, max_y - y_offset);
    }


// pass 4: draw the score
    current_time = 0;
    double line_start_time = 0;
// the cursor extents for the current line
    int cursor_y1 = 0;
    int cursor_y2 = 0;

// reset the temporaries
    for(int i = 0; i < staves; i++)
    {
        Staff *staff = score->staves.get(i);
        staff->reset(0);
    }

//printf("MWindow::draw_score %d lines=%d\n", __LINE__, score->lines.size());
    for(int line_n = 0; line_n < score->lines.size(); line_n++)
    {
        line = score->lines.get(line_n);
//        if(line->page != capture_page) continue;
        
        
        current_time = line->start_time;
//printf("MWindow::draw_score %d line=%d current_time=%f\n",
//__LINE__, line_n, current_time);

// draw the cursor
        if(line->page == capture_page &&
            selection_end >= line->start_time &&
            selection_start <= line->end_time &&
            selection_line == line_n)
        {
// single staff
            if(current_staff >= 0 && current_staff < score->staves.size())
            {
                cursor_y1 = line->y1(current_staff) + line->min_y(current_staff);
                cursor_y2 = line->y1(current_staff) + line->max_y(current_staff);
            }
            else
            if(current_staff < 0 && score->staves.size() > 0)
            {
                int last = score->staves.size() - 1;
                cursor_y1 = line->y1(0) + line->min_y(0);
                cursor_y2 = line->y1(last) + line->max_y(last);
            }

            mwindow->set_color(BLUE);
// full height of line
            int x = cursor_x1 - line->x1 + line->x_pad;
            mwindow->set_line_dashes(1);
            mwindow->BC_Window::draw_line(x,
                line->y1(0) + line->min_y(0),
                x,
                line->y1(staves - 1) + line->max_y(staves - 1));
            mwindow->set_line_dashes(0);
// selected staff only
            mwindow->draw_box(x, 
                cursor_y1, 
                cursor_x2 - cursor_x1, 
                cursor_y2 - cursor_y1);
            mwindow->set_color(BLACK);
        }

//printf("MWindow::draw_score %d line_n=%d %f %f\n", 
//__LINE__, line_n, line->start_time, line->end_time);
// side bars
//         int last = score->staves.size() - 1;
//         int min_y = line->y1.get(0);
//         int max_y = line->y1.get(last) + 4 * LINE_SPACING;
//         mwindow->BC_Window::draw_line(x1, min_y, x1, max_y);
//         mwindow->BC_Window::draw_line(x2, min_y, x2, max_y);

// draw staff lines
        if(line->page == capture_page)
        {
            for(int i = 0; i < score->staves.size(); i++)
            {
                Staff *staff = score->staves.get(i);

                for(int j = 0; j < 5; j++)
                {
                    mwindow->BC_Window::draw_line(x1, 
                        line->y1(i) + j * LINE_SPACING, 
                        x2, 
                        line->y1(i) + j * LINE_SPACING);
                }

    // replicate cleffs, key signatures, 8va markers
                if(line_n > 0)
                {
                    x = x1;

    // replicate the cleff
                    if(staff->current_cleff_obj)
                    {
                        Group *group = staff->current_cleff_obj;
                        int min_x = group->get_x();
                        DrawObject *image = group->images.get(0);
    // printf("MWindow::draw_score %d x=%d image->x=%d min_x=%d\n", 
    // __LINE__, x, image->x, min_x);
                        mwindow->draw_pixmap(image->pixmap,
                            x + image->x - min_x,
                            image->y + line->y1(i));
                        x += group->get_w() + BEAT_PAD;
                    }

    // replicate the key signature
                    if(staff->current_key)
                    {
                        Group *group = staff->current_key;
                        int min_x = group->get_x();
                        for(int k = 0; k < group->images.size(); k++)
                        {
                            DrawObject *image = group->images.get(k);
                            mwindow->draw_pixmap(image->pixmap,
                                x + image->x - min_x,
                                image->y + line->y1(i));
                        }
                        x += group->get_w() + BEAT_PAD;
                    }

// extend previous 8va onto new line
                    if(staff->current_8va)
                    {
                        Group *temp_8va = line->get_temp_8va(staff->current_8va);
//printf("Capture::draw_score %d current_8va=%p temp_8va=%p\n", 
//__LINE__, staff->current_8va, temp_8va);
                        if(temp_8va)
                        {
                            DrawObject *image = temp_8va->images.get(0);
// only the current_8va x2 is updated
                            int image_x2 = staff->current_8va->images.get(0)->x2;
//printf("Capture::draw_score %d line=%d x2=%d x1=%d drawing extended 8va\n", 
//__LINE__, score->lines.size() - 1, image->x2, line->x1);
                            if(image_x2 > line->x1)
                            {
                                int min_x = temp_8va->get_x();
                                mwindow->draw_pixmap(image->pixmap,
                                    x + image->x - min_x,
                                    image->y + line->y1(i));
                                int x1 = x + image->x - min_x + image->pixmap->get_w();
                                int x2 = x + image_x2 - line->x1;
                                int y2 = image->y + line->y1(i) + image->pixmap->get_h() / 2;
                                draw_8va_line(temp_8va, x1, x2, y2);
                            }
                        }
                    }
                }
            }
        }


//printf("MWindow::draw_score %d start_time=%f end_time=%f current_time=%f x1=%d\n",
//__LINE__, line->start_time, line->end_time, current_time, line->x1);

        while(current_time < line->end_time)
        {
            double next_time = 0x7fffffff;
            int got_next = 0;
// draw all the objects at the current time
            for(int i = 0; i < score->staves.size(); i++)
            {
                Staff *staff = score->staves.get(i);
                int y = line->y1(i);

// array range used by the current beat
                staff->beat_start = staff->beat_end;
                for(int j = staff->beat_start; j < staff->groups.size(); j++)
                {
                    Group *group = staff->groups.get(j);
                    if(group->type == IS_OCTAVE)
                        group = line->get_temp_8va(group);
                    if(!group) continue;

                    if(group->time == current_time)
                    {
    // draw it
//printf("MWindow::draw_score %d line=%d %f current_time=%f\n",
//__LINE__, line_n, line->end_time, current_time);
                        draw_group(line, y, staff, group);
                        staff->beat_end = j + 1;
                    }
                    else
    // future beat
                    if(group->time > current_time &&
                        next_time > group->time)
                    {
                        next_time = group->time;
                        got_next = 1;
                    }
                }
            }

            if(!got_next) break;
    // advance the time to the next beat in all the staves
            current_time = next_time;
        }
    }


    if(do_flash) mwindow->flash();
    if(do_lock) mwindow->unlock_window();

//    score->dump_beats();
}

void Capture::button_press_event()
{
    Score *score = Score::instance;

// keep menu in foreground
    if(!CaptureMenu::instance->get_hidden())
    {
        CaptureMenu::instance->put_event([](void *ptr)
        { CaptureMenu::instance->raise_window(1); }, 0);
    }

// escape out of the current operation
    if(mwindow->current_operation != IDLE &&
        mwindow->get_buttonpress() == 3)
    {
        mwindow->hide_cursor();
        mwindow->current_operation = IDLE;
        CaptureMenu::instance->put_event([](void *ptr)
        { CaptureMenu::instance->update_buttons(); }, 0);
        return;
    }

    if(mwindow->current_operation == ERASE_NOTES)
    {
        int x, y, w, h, staff_n, group_n, image_n;
        if(score->find_delete_object(mwindow->get_relative_cursor_x(), 
            mwindow->get_relative_cursor_y(), 
            &staff_n, 
            &group_n, 
            &image_n,
            &x,
            &y,
            &w,
            &h))
        {
            Staff *staff = score->staves.get(staff_n);
            Group *group = staff->groups.get(group_n);
            DrawObject *image = group->images.get(image_n);
// printf("Capture::button_press_event %d staff_n=%d group=%p group_n=%d image_n=%d type=%d note=%p\n", 
// __LINE__, 
// staff_n,
// group,
// group_n,
// image_n,
// group->type,
// image->note);
            int redraw = 0;
            switch(group->type)
            {
                case IS_CHORD:
                    if(image->note)
                    {
                        push_undo_before();
                        group->notes.remove_object(image->note);
// remove the entire beat from 1 staff
                        if(group->notes.size() <= 0)
                            score->delete_object(staff, group->time, group->length);
                        push_undo_after(1);
                        redraw = 1;
                    }
                    break;
                case IS_OCTAVE:
// this object overlaps.  don't shift anything
                    push_undo_before();
                    staff->groups.remove_object_number(group_n);
                    push_undo_after(1);
                    redraw = 1;
                    break;
                case IS_BAR:
// delete the bar from all the staves
                    push_undo_before();
                    score->delete_object(0, group->time, group->length);
                    push_undo_after(1);
                    redraw = 1;
                    break;
                case IS_REST:
                case IS_KEY:
                case IS_CLEFF:
                {
// delete the object from 1 staff
                    push_undo_before();
                    score->delete_object(staff, group->time, group->length);
                    push_undo_after(1);
                    redraw = 1;
                    break;
                }
            }
            if(redraw)
            {
                draw_score(1, 0);
                mwindow->update_cursor(mwindow->get_cursor_x(),
                    mwindow->get_cursor_y());
            }
        }
    }
    else
    {
// find position of insertion point
        for(int line_n = 0; line_n < score->lines.size(); line_n++)
        {
            Line *line = score->lines.get(line_n);
            if(line->page != capture_page) continue;

            for(int i = 0; i < score->staves.size(); i++)
            {
                Staff *staff = score->staves.get(i);
                if(mwindow->get_relative_cursor_y() >= line->y1(i) + line->min_y(i) &&
                    mwindow->get_relative_cursor_y() < line->y1(i) + line->max_y(i))
                {
                    int got_it = 0;
                    for(int j = score->beats.size() - 1; j >= 0; j--)
                    {
                        Beat *beat = score->beats.get(j);
                        int x1 = beat->x - line->x1 + line->x_pad;

    // cursor right of the current beat
                        if(x1 < mwindow->get_relative_cursor_x() ||  
    // cursor left of the 1st original beat in the line
                            beat->time == line->start_time)
                        {
                            button_press2(line_n, beat, i);
                            got_it = 1;
                            break;
                        }
                    }
    //printf("MWindow::button_press %d %d %f\n", __LINE__, got_it, selection_start);
                    break;
                }
            }
        }
    }
}

void Capture::button_press2(int line_n, Beat *beat, int staff_n)
{
    int redraw = 0;
    Score *score = Score::instance;
    Staff *staff = score->staves.get(staff_n);
    Line *line = score->lines.get(line_n);
    switch(mwindow->current_operation)
    {
        case CAPTURE_REST:
        {
            push_undo_before();
            Group *group = new Group(beat->time, IS_REST);
            group->length = 1;
            score->insert_object(staff, group, beat->time, group->length);
            push_undo_after(1);
            redraw = 1;
            break;
        }

        case CAPTURE_KEY:
        {
            push_undo_before();
            Group *group = new Group(beat->time, IS_KEY);
            group->length = 1;
            group->key = current_key;
            score->insert_object(staff, group, beat->time, group->length);
            push_undo_after(1);
            redraw = 1;
            break;
        }

        case CAPTURE_BAR:
        {
            push_undo_before();
            
// bars go in all the staves
            score->insert_object(0, 0, beat->time, 1);
            for(int i = 0; i < score->staves.size(); i++)
            {
                Staff *staff2 = score->staves.get(i);
                Group *group = new Group(beat->time, IS_BAR);
                staff2->insert_before(beat->time, group);
            }
            push_undo_after(1);
            redraw = 1;
            break;
        }

        case DRAW_8VA_START:
        {
            push_undo_before();
            Group *group = new Group(beat->time, IS_OCTAVE);
// find direction of the 8va
//printf("Capture::button_press_event %d\n", __LINE__);
            if(mwindow->get_relative_cursor_y() < line->y1(staff_n) + LINE_SPACING * 2)
                group->octave = 1;
            else
                group->octave = -1;
            group->length = 1;
            staff->insert_before(beat->time, group);
            push_undo_after(1);
            redraw = 1;
            break;
        }
        
        case DRAW_8VA_END:
        {
// find nearest 8va
            for(int i = staff->groups.size() - 1; i >= 0; i--)
            {
                Group *group = staff->groups.get(i);
                if(group->time <= beat->time &&
                    group->type == IS_OCTAVE)
                {
                    push_undo_before();
                    group->length = beat->time - group->time;
//printf("Capture::button_press2 %d %f\n", __LINE__, group->length);
// don't handle beats under a quarter note for now
                    if(group->length < 0) group->length = 1;
                    push_undo_after(1);
                    redraw = 1;
                    break;
                }
            }
            break;
        }

        default:
// reposition cursor
            current_staff = staff_n;
//printf("Capture::button_press2 %d time=%f\n",
//__LINE__, beat->time);
            selection_start = selection_end = beat->time;
            selection_line = line_n;
            draw_score(1, 1);
            break;
    }
    
    if(redraw)
    {
        draw_score(1, 0);
        mwindow->update_cursor(mwindow->get_cursor_x(),
            mwindow->get_cursor_y());
    }
}

int Capture::cursor_motion_event()
{
    if(mwindow->current_operation == DRAW_8VA_START ||
        mwindow->current_operation == DRAW_8VA_END ||
        mwindow->current_operation == ERASE_NOTES ||
        mwindow->current_operation == CAPTURE_REST ||
        mwindow->current_operation == CAPTURE_KEY ||
        mwindow->current_operation == CAPTURE_BAR ||
        mwindow->current_operation == RECORD_MIDI ||
        mwindow->current_operation == IDLE)
    {

        mwindow->update_cursor(mwindow->get_cursor_x(), 
            mwindow->get_cursor_y());
        mwindow->flush();
// the raspberry pi accumulates drawing commands after the flush, so we need
// to wait for it to finish
        mwindow->sync_display();
        return 1;
    }
    return 0;
}


void Capture::draw_cursor()
{
    Score *score = Score::instance;
    int got_it = 0;
// highlight the object to delete
    if(mwindow->current_operation == ERASE_NOTES)
    {
        int x, y, w, h, staff_n, group_n, image_n;

        if(score->find_delete_object(mwindow->cursor_x, 
            mwindow->cursor_y, 
            &staff_n, 
            &group_n, 
            &image_n,
            &x,
            &y,
            &w,
            &h))
        {
            int margin = 5;
// light up the red for more visibility of the small objects
            mwindow->set_color(WHITE);
            mwindow->set_inverse();
            mwindow->draw_fg_rect(x, 
                y, 
                w, 
                h);
// draw crosshair
            mwindow->set_line_dashes(1);
            mwindow->draw_fg_line(0, 
                mwindow->cursor_y, 
                x - margin, 
                mwindow->cursor_y);
            mwindow->draw_fg_line(x + w + margin, 
                mwindow->cursor_y, 
                mwindow->get_w(), 
                mwindow->cursor_y);
            mwindow->draw_fg_line(mwindow->cursor_x, 
                0,  
                mwindow->cursor_x, 
                y - margin);
            mwindow->draw_fg_line(mwindow->cursor_x, 
                y + h + margin,  
                mwindow->cursor_x, 
                mwindow->get_h());
            mwindow->set_line_dashes(0);
            mwindow->set_opaque();
        }
        else
        {
            mwindow->set_color(WHITE);
            mwindow->set_inverse();
            mwindow->set_line_dashes(1);
// draw crosshair
            mwindow->set_line_dashes(1);
            mwindow->draw_fg_line(0, 
                mwindow->cursor_y, 
                mwindow->get_w(), 
                mwindow->cursor_y);
            mwindow->draw_fg_line(mwindow->cursor_x, 
                0, 
                mwindow->cursor_x, 
                mwindow->get_h());
            mwindow->set_line_dashes(0);
            mwindow->set_opaque();
        }
    }
    else
// the crosshair
    if(mwindow->current_operation == DRAW_8VA_START ||
        mwindow->current_operation == DRAW_8VA_END ||
        mwindow->current_operation == CAPTURE_REST ||
        mwindow->current_operation == RECORD_MIDI ||
        mwindow->current_operation == CAPTURE_KEY ||
        mwindow->current_operation == CAPTURE_BAR ||
        mwindow->current_operation == IDLE)
    {
// detect when we're over a valid area with the button press algorithm
        int beat_x = -1;
        for(int line_n = 0; line_n < score->lines.size() && !got_it; line_n++)
        {
            Line *line = score->lines.get(line_n);
            for(int i = 0; i < score->staves.size() && !got_it; i++)
            {
                Staff *staff = score->staves.get(i);
                if(mwindow->cursor_y >= line->y1(i) + line->min_y(i) &&
                    mwindow->cursor_y < line->y1(i) + line->max_y(i))
                {
// Use the beat coordinate
                    for(int j = score->beats.size() - 1; j >= 0; j--)
                    {
                        Beat *beat = score->beats.get(j);
                        int x1 = beat->x - line->x1 + line->x_pad;
// cursor right of the current beat
                        if(x1 < mwindow->cursor_x ||  
// cursor left of the 1st original beat in the line
                            beat->time == line->start_time)
                        {
                            got_it = 1;
                            beat_x = x1;
                            break;
                        }
                    }
                }
            }
        }

//printf("Capture::draw_cursor %d %d %d\n", 
//__LINE__, mwindow->cursor_x, mwindow->cursor_y);
        mwindow->set_color(WHITE);
        mwindow->set_inverse();
        mwindow->set_line_dashes(1);

//         int icon_w;
//         int icon_h;
//         BC_Pixmap *icon;
//         if(mwindow->current_operation == DRAW_8VA_START)
//             icon = start_8va;
//         else
//             icon = end_8va;
//         icon_w = icon->get_w();
//         icon_h = icon->get_h();
// 
        mwindow->draw_fg_line(0, 
            mwindow->cursor_y, 
            mwindow->get_w(), 
            mwindow->cursor_y);
        if(beat_x >= 0)
            mwindow->draw_fg_line(beat_x, 
                0, 
                beat_x, 
                mwindow->get_h());

// icon is only necessary if it automatically changes modes
//         if(got_it)
//             mwindow->draw_fg_pixmap(icon, 
// 	            mwindow->cursor_x - icon_w, 
// 	            mwindow->cursor_y - icon_h);


        mwindow->set_line_dashes(0);
        mwindow->set_opaque();
    }
}


void Capture::load_undo(CaptureUndo *undo)
{
    ::capture_page = undo->capture_page;
    ::current_staff = undo->current_staff;
    ::selection_start = undo->selection_start;
    ::selection_end = undo->selection_end;
    ::score_changed = undo->score_changed;
    CaptureMenu::instance->update_save();
    Score::instance->copy_from(undo->score);
    Score::instance->clean();
    draw_score();
}


void Capture::pop_undo()
{
    if(current_undo > 0)
    {
        current_undo--;
        load_undo(undo_before[current_undo]);
    }
}

void Capture::pop_redo()
{
    if(current_undo < total_undos)
    {
        load_undo(undo_after[current_undo]);
        current_undo++;
    }
}

void Capture::push_undo_before()
{
// free up a level
    if(current_undo >= CAPTURE_UNDOS)
    {
        CaptureUndo *temp_before = undo_before[0];
        CaptureUndo *temp_after = undo_after[0];
        for(int i = 0; i < CAPTURE_UNDOS - 1; i++)
        {
            undo_before[i] = undo_before[i + 1];
            undo_after[i] = undo_after[i + 1];
        }
        undo_before[CAPTURE_UNDOS - 1] = temp_before;
        undo_after[CAPTURE_UNDOS - 1] = temp_after;
        current_undo--;
        total_undos--;
    }

// put in current level & truncate redos in the after step
    undo_before[current_undo]->setup();
}

void Capture::push_undo_after(int changed)
{
    Score *score = Score::instance;
    score->clean();
    score_changed = changed;
    undo_after[current_undo]->setup();
    current_undo++;
    CaptureMenu::instance->update_save();
    total_undos = current_undo;
}

void Capture::set_unchanged()
{
    for(int i = 0; i < total_undos; i++)
    {
        if(i == current_undo) 
        {
            undo_before[i]->score_changed = 0;
            undo_after[i]->score_changed = 1;
        }
        else
        if(i == current_undo - 1)
        {
            undo_before[i]->score_changed = 1;
            undo_after[i]->score_changed = 0;
        }
        else
        {
            undo_before[i]->score_changed = 1;
            undo_after[i]->score_changed = 1;
        }
    }
}

void Capture::next_page()
{
    capture_page++;
    draw_score(1, 1);
}

void Capture::prev_page()
{
    if(capture_page > 0)
    {
        capture_page--;
        draw_score(1, 1);
    }
}


void Capture::new_score()
{
    push_undo_before();

    Score::instance->clear();
    score_path[0] = 0;
    Staff *treble = Score::instance->staves.append(new Staff);
    Staff *bass = Score::instance->staves.append(new Staff);

    Group *group;
    group = treble->groups.append(new Group(0, IS_CLEFF));
    group->cleff = TREBLE;

    group = bass->groups.append(new Group(0, IS_CLEFF));
    group->cleff = BASS;

    capture_page = 0;
    score_changed = 0;
    selection_start = selection_end = treble->max_beat();
    current_staff = 0;
    push_undo_after(0);

    Score::instance->dump();
    draw_score();
}


int Capture::save_score()
{
    int result = 0;
// construct new path
    if(score_path[0] == 0)
    {
        int got_it = 0;
        for(int i = 0; i < 255; i++)
        {
            sprintf(score_path, "%sscore%d.txt", READER_PATH, i);
            FILE *fd = fopen(score_path, "r");
            if(!fd)
            {
                got_it = 1;
                break;
            }
            fclose(fd);
        }
        if(!got_it)
        {
            score_path[0] = 0;
            return 1;
        }
    }

    FILE *fd = fopen(score_path, "w");
    if(fd)
    {
        if(Score::instance->save(fd))
        {
            score_path[0] = 0;
            result = 1;
        }
        else
        {
// success
            score_changed = 0;
// set all the undo levels except the current one to changed
            set_unchanged();
            CaptureMenu::instance->update_save();
        }
        fclose(fd);
    }
    
    
    Capture::instance->draw_score();
    return result;
}

char* skipwhite(char *ptr)
{
    while(*ptr != 0 && (*ptr == ' ' || *ptr == '\t' || *ptr == '\n'))
        ptr++;
    
    return ptr;
}

char* getcommand(char *ptr, char *result)
{
    result[0] = 0;
    char *ptr2 = result;
    while(*ptr != 0 && *ptr != ' ' && *ptr != '\t' && *ptr != '\n')
        *ptr2++ = *ptr++;
    *ptr2 = 0;
    return ptr;
}

char* getparam(char *ptr, char *param, char *value)
{
    param[0] = 0;
    value[0] = 0;
    char *ptr2 = param;
    while(*ptr != 0 && *ptr != ' ' && *ptr != '\t' && *ptr != '\n' && *ptr != '=')
        *ptr2++ = *ptr++;
    *ptr2 = 0;

    if(*ptr == '=')
        ptr++;

    ptr2 = value;
    while(*ptr != 0 && *ptr != ' ' && *ptr != '\t' && *ptr != '\n')
        *ptr2++ = *ptr++;
    *ptr2 = 0;

    return ptr;
}

int Capture::load_score(char *path)
{
    int result = 0;
    char string[BCTEXTLEN];
    char param[BCTEXTLEN];
    char value[BCTEXTLEN];

    strcpy(score_path, path);
    FILE *fd = fopen(score_path, "r");

    if(fd)
    {
        Score::instance->clear();
        Staff *staff = 0;
        Group *group = 0;


        while(!feof(fd))
        {
            char *line = fgets(string, BCTEXTLEN, fd);
            if(!line || line[0] == 0) break;

            char *ptr = skipwhite(line);
// comment line or empty
            if(*ptr == '#' || *ptr == 0) continue;
            char command[BCTEXTLEN];
            ptr = getcommand(ptr, command);

            if(!strcmp(command, "SCORE"))
            {
#define GETPARAMS1 \
    while(*ptr != 0 && *ptr != '\n') \
    { \
        ptr = skipwhite(ptr); \
        ptr = getparam(ptr, param, value);

#define GETPARAMS2 }

                GETPARAMS1
                    if(!strcmp(param, "CURRENT_STAFF"))
                        current_staff = atoi(value);
                    else
                    if(!strcmp(param, "SELECTION_START"))
                        selection_start = atof(value);
                    else
                    if(!strcmp(param, "SELECTION_END"))
                        selection_end = atof(value);
                GETPARAMS2
            }
            else
            if(!strcmp(command, "STAFF"))
            {
                staff = Score::instance->staves.append(new Staff);
                group = 0;
//                staff->dump();
            }
            else
            if(!strcmp(command, "GROUP"))
            {
                group = staff->groups.append(new Group);
                GETPARAMS1
                    if(!strcmp(param, "TYPE"))
                        group->type = Group::text_to_type(value);
                    else
                    if(!strcmp(param, "TIME"))
                        group->time = atof(value);
                    else
                    if(!strcmp(param, "LENGTH"))
                        group->length = atof(value);
                    else
                    if(!strcmp(param, "CLEFF"))
                        group->cleff = atoi(value);
                    else
                    if(!strcmp(param, "KEY"))
                        group->key = atoi(value);
                    else
                    if(!strcmp(param, "OCTAVE"))
                        group->octave = atoi(value);
                GETPARAMS2
//                group->dump();
            }
            else
            if(!strcmp(command, "NOTE"))
            {
                Note *current_note = group->notes.append(new Note);
                GETPARAMS1
                    if(!strcmp(param, "PITCH"))
                        current_note->pitch = atoi(value);
                    else
                    if(!strcmp(param, "ACCIDENTAL"))
                        current_note->accidental = atoi(value);
                GETPARAMS2
            }
        }
        fclose(fd);
        
        reset_undo();
        score_changed = 0;
        capture_page = 0;
        CaptureMenu::instance->update_save();
    }

//    Score::instance->dump();
    draw_score(1, 1);

    return result;
}

void Capture::prev_beat()
{
    Score *score = Score::instance;

    if(selection_start > 0)
    {
        selection_start -= 1;
        selection_end = selection_start;
        draw_score(1, 1);
    }
    else
    if(current_staff < score->staves.size())
    {
        double max_beat = score->max_beat();
        selection_start = max_beat;
        selection_end = selection_start;
        draw_score(1, 1);
    }
}

void Capture::next_beat()
{
    Score *score = Score::instance;

    if(current_staff < score->staves.size())
    {
        selection_start += 1;
        double max_beat = score->max_beat();
// printf("Capture::next_beat %d selection_start=%f max_beat=%f\n", 
// __LINE__, selection_start, max_beat);
        if(selection_start > max_beat)
            selection_start = 0;
        selection_end = selection_start;
        draw_score(1, 1);
    }
}

void Capture::prev_staff()
{
    Score *score = Score::instance;

    current_staff--;
    if(current_staff < 0)
        current_staff = score->staves.size() - 1;
    if(current_staff < 0)
        current_staff = 0;

    if(current_staff < score->staves.size())
    {
        double max_beat = score->max_beat();
        if(selection_start > max_beat)
            selection_start = max_beat;
        selection_end = selection_start;
        draw_score(1, 1);
    }
}

void Capture::next_staff()
{
    Score *score = Score::instance;

    current_staff++;
    if(current_staff >= score->staves.size())
        current_staff = 0;

    if(current_staff < score->staves.size())
    {
        double max_beat = score->max_beat();
        if(selection_start > max_beat)
            selection_start = max_beat;
        selection_end = selection_start;
        draw_score(1, 1);
    }
}







