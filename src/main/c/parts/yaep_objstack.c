/*
   YAEP (Yet Another Earley Parser)

   Copyright (c) 1997-2018 Vladimir Makarov <vmakarov@gcc.gnu.org>
   Copyright (c) 2025      Fredrik Öhrström <oehrstroem@gmail.com>

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files (the
   "Software"), to deal in the Software without restriction, including
   without limitation the rights to use, copy, modify, merge, publish,
   distribute, sublicense, and/or sell copies of the Software, and to
   permit persons to whom the Software is furnished to do so, subject to
   the following conditions:

   The above copyright notice and this permission notice shall be included
   in all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

/* FILE NAME:   objstack.c

   TITLE:       Package for work with stacks of objects (OS)

   DESCRIPTION:
       This file implements internal functions of the package.

   SPECIAL CONSIDERATION:
       The following functions are to be used only by the package
       macros.  Remember that they are internal functions - all work
       with OS is executed through the macros.
         Defining macro `NDEBUG' (e.g. by option `-D' in C compiler
       command line) during the file compilation disables to fix
       some internal errors and errors of usage of the package.

*/

#ifndef BUILDING_DIST_XMQ

#include <assert.h>
#include <string.h>

#include "yaep_allocate.h"
#include "yaep_objstack.h"

#endif

#ifdef YAEP_OBJSTACK_MODULE

/* The function implements macro `OS_CREATE' (creation of stack of
   object).  OS must be created before any using other macros of the
   package for work with given OS. */

void
_OS_create_function (os_t * os, size_t initial_segment_length)
{
  if (initial_segment_length == 0) initial_segment_length = OS_DEFAULT_SEGMENT_LENGTH;

  size_t segment_size = initial_segment_length + sizeof (struct _os_segment);
  os->os_current_segment = (struct _os_segment*)yaep_malloc (os->os_alloc, segment_size);
  os->os_current_segment->os_segment_size = segment_size;
  os->os_current_segment->os_previous_segment = NULL;
  os->os_top_object_start = (char *)_OS_ALIGNED_ADDRESS (os->os_current_segment->os_segment_content);
  os->os_top_object_stop = os->os_top_object_start;
  os->os_segment_stop = os->os_top_object_start + initial_segment_length;
  os->initial_segment_length = initial_segment_length;
}

/* The function implements macro `OS_DELETE' (freeing memory allocated
   for OS).  Any work (except for creation) with given OS is not
   possible after evaluation of this macros.  The macro has not side
   effects. */

void
_OS_delete_function (os_t * os)
{
  struct _os_segment *current_segment, *previous_segment;

  assert (os->os_top_object_start != NULL);
  os->os_top_object_start = NULL;
  for (current_segment = os->os_current_segment; current_segment != NULL;
       current_segment = previous_segment)
    {
      previous_segment = current_segment->os_previous_segment;
      yaep_free (os->os_alloc, current_segment);
    }
  os->os_current_segment = NULL;
}

/* The following function implements macro `OS_EMPTY' (freeing memory
   allocated for OS except for the first segment). */

void
_OS_empty_function (os_t * os)
{
  struct _os_segment *current_segment, *previous_segment;

  assert (os->os_top_object_start != NULL && os->os_current_segment != NULL);
  current_segment = os->os_current_segment;
  for (;;)
    {
      previous_segment = current_segment->os_previous_segment;
      if (previous_segment == NULL)
	break;
      yaep_free (os->os_alloc, current_segment);
      current_segment = previous_segment;
    }
  os->os_current_segment = current_segment;
  os->os_top_object_start
    = (char *) _OS_ALIGNED_ADDRESS (current_segment->os_segment_content);
  os->os_top_object_stop = os->os_top_object_start;
  os->os_segment_stop = os->os_top_object_start + os->initial_segment_length;
}

/* The function implements macro `OS_ADD_STRING' (addition of string
   STR (with end marker is '\0') to the end of OS).  Remember that the
   OS place may be changed after the call. */

void
_OS_add_string_function (os_t * os, const char *str)
{
    size_t string_length;

    assert (os->os_top_object_start != NULL);
    if (str == NULL) return;
    if (os->os_top_object_stop != os->os_top_object_start)
    {
        OS_TOP_SHORTEN (*os, 1);
    }
    string_length = strlen (str) + 1;
    if (string_length > (size_t) (os->os_segment_stop - os->os_top_object_stop))
    {
        _OS_expand_memory (os, string_length);
    }
    memcpy( os->os_top_object_stop, str, string_length);
    os->os_top_object_stop = os->os_top_object_stop + string_length;
}

/* The function creates new segment for OS.  The segment becames
   current and its size becames equal to about one and a half of the
   top object length accounting for length of memory which will be
   added after the call (but not less than the default segment
   length).  The function deletes the segment which was current if the
   segment contained only the top object.  Remember that the top
   object place may be changed after the call. */

void
_OS_expand_memory (os_t * os, size_t additional_length)
{
    size_t os_top_object_length, segment_length;
    struct _os_segment *new_segment, *previous_segment;
    char *new_os_top_object_start;

    assert (os->os_top_object_start != NULL);
    os_top_object_length = OS_TOP_LENGTH(*os);

    segment_length = os_top_object_length + additional_length;
    segment_length += segment_length / 2 + 1;

    if (segment_length < OS_DEFAULT_SEGMENT_LENGTH)
    {
        segment_length = OS_DEFAULT_SEGMENT_LENGTH;
    }

    size_t new_segment_size = segment_length + sizeof (struct _os_segment);
    new_segment = (struct _os_segment*)yaep_malloc (os->os_alloc, new_segment_size);
    new_segment->os_segment_size = new_segment_size;
    new_os_top_object_start = (char *)_OS_ALIGNED_ADDRESS (new_segment->os_segment_content);
    memcpy (new_os_top_object_start, os->os_top_object_start, os_top_object_length);

    if (os->os_top_object_start == (char *)_OS_ALIGNED_ADDRESS (os->os_current_segment->os_segment_content))
    {
        previous_segment = os->os_current_segment->os_previous_segment;
        yaep_free (os->os_alloc, os->os_current_segment);
    }
    else
    {
        previous_segment = os->os_current_segment;
    }
    os->os_current_segment = new_segment;
    new_segment->os_previous_segment = previous_segment;

    os->os_top_object_start = new_os_top_object_start;
    os->os_top_object_stop = os->os_top_object_start + os_top_object_length;
    os->os_segment_stop = os->os_top_object_start + segment_length;
}

size_t objstack_memusage(os_t *os)
{
    if (!os) return 0;

    size_t sum = 0;
    struct _os_segment *curr = os->os_current_segment;

    while (curr)
    {
        sum += curr->os_segment_size;
        curr = curr->os_previous_segment;
    }

    return sum;
}

#endif
