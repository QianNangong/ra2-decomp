# SPDX-License-Identifier: MIT
"""Inspect what reached Direct2D during the synchronous front-end slides."""

import csv
from pathlib import Path


MAIN, SINGLE, SKIRMISH, MAPS, RANDOM = 226, 256, 258, 107, 261
CAMPAIGN, OPTIONS, KEYBOARD, EXTRAS = 148, 213, 163, 257
TITLE_PAGES = (MAIN, SINGLE, EXTRAS)
NAMES = {MAIN: 'main', SINGLE: 'single', SKIRMISH: 'skirmish', MAPS: 'maps', RANDOM: 'random',
         CAMPAIGN: 'campaign', OPTIONS: 'options', KEYBOARD: 'keyboard', EXTRAS: 'extras'}


def check(path: Path, skirmish: bool, generated: bool = False, *, ra2=False, compact=False, title_loop=False) -> None:
    with path.open(newline='') as stream:
        rows = list(csv.DictReader(stream))

    def milliseconds(a, b):
        return (int(rows[b]['us']) - int(rows[a]['us'])) / 1000

    def frames(a, b):
        return [r for r in rows[a:b] if r['event'] == 'frame']

    def title_frames(a, b):
        return [int(r['step']) for r in rows[a:b] if r['event'] == 'title']

    if title_loop and not any(r['event'] == 'title-loop' for r in rows):
        raise ValueError('The title movie never looped')

    steps_per_slide = 15 if compact else 18
    slides = []
    for start, row in enumerate(rows):
        event, page = row['event'], int(row['id'])
        if event not in ('in', 'out') or page not in NAMES:
            continue
        name = f'{NAMES[page]} {event}'
        end = next((i for i in range(start + 1, len(rows)) if rows[i]['event'] == event + '-end'), None)
        if end is None or rows[end]['id'] != row['id']:
            raise ValueError(f'Unfinished slide {name}')
        steps = [i for i in range(start, end) if rows[i]['event'] == 'cel']
        if (int(row['step']) != steps_per_slide or [int(rows[i]['step']) for i in steps] != list(range(steps_per_slide))
                or milliseconds(start, end) < steps_per_slide * 30 - 5):
            raise ValueError(f'Expected {steps_per_slide} steps at 30 ms each in {name}')
        for i, (a, b) in enumerate(zip(steps, steps[1:] + [end])):
            if not frames(a, b):
                raise ValueError(f'Missing Direct2D frame at step {i} of {name}')
        shown = frames(start, end)
        if len({r['right'] for r in shown}) < 10:
            raise ValueError(f'No sidebar animation in {name}')
        if page in TITLE_PAGES:
            movie = title_frames(start, end)
            if len(movie) != len(steps) or len(set(movie)) < 3 or len({r['left'] for r in shown}) < 3:
                raise ValueError(f'Title playback or presentation stalled during {name}')
            if any(nxt < prev for prev, nxt in zip(movie, movie[1:])) and not any(
                    r['event'] == 'title-loop' for r in rows[start:end]):
                raise ValueError(f'Title movie restarted during {name}')
        # RA2's map and lobby backgrounds are much darker than the YR art.
        minimum = 3000 if ra2 and page in (SKIRMISH, MAPS) else 5000
        if compact:
            minimum //= 2
        if page in (*TITLE_PAGES, SKIRMISH, MAPS) and min(int(r['lit']) for r in shown) < minimum:
            raise ValueError(f'Title or map panel was cleared during {name}')
        slides.append((page, event, start, end, shown[-1]))

    required = {(MAIN, EXTRAS), (EXTRAS, MAIN), (MAIN, OPTIONS), (OPTIONS, KEYBOARD), (KEYBOARD, OPTIONS),
                (OPTIONS, MAIN), (MAIN, SINGLE)}
    if skirmish:
        required.update({(SINGLE, SKIRMISH), (SKIRMISH, MAPS), (MAPS, SKIRMISH),
                         (MAPS, RANDOM), (RANDOM, MAPS), (SKIRMISH, SINGLE), (SINGLE, MAIN)})
    else:
        required.add((SINGLE, CAMPAIGN))
    if generated:
        required.add((RANDOM, SKIRMISH))
    # A game or a modal confirmation can run between two appearances of
    # the same page. Only compare direct transitions to another menu.
    direct = required.copy()
    for (old, leave, a, b, last), (new, enter, c, d, _) in zip(slides, slides[1:]):
        if leave != 'out' or enter != 'in' or (old, new) not in direct:
            continue
        name = f'{NAMES[old]} -> {NAMES[new]}'
        if any(r['event'] in ('in', 'out', 'ready', 'click') for r in rows[b + 1:c]):
            raise ValueError(f'Another screen interrupted {name}')
        if any((r['left'], r['right']) != (last['left'], last['right']) for r in frames(b, c)):
            raise ValueError(f'Unexpected intermediate frame in {name}')
        if old in TITLE_PAGES and new in TITLE_PAGES:
            previous = title_frames(a, b)[-1]
            current = title_frames(c, d)[0]
            if any(r['event'] == 'title-open' for r in rows[b:c + 1]):
                raise ValueError(f'Reopened title movie between pages in {name}')
            if current < previous and not any(r['event'] == 'title-loop' for r in rows[b:d]):
                raise ValueError(f'Rewound title movie in {name}: {previous} -> {current}')
            print(f'TEST {name} title {previous} -> {current}')
        print(f'TEST {name} out {milliseconds(a, b):.1f} ms, gap {milliseconds(b, c):.1f} ms, '
              f'in {milliseconds(c, d):.1f} ms')
        required.discard((old, new))
    if required:
        raise ValueError(f'Missing menu transitions {sorted(required)}')
