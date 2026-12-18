### Tidecount

*Good morning from the moon.*

Tidecount is a tiny command-line program that runs when you log in and prints three lines: today’s moon phase, how many days until the next full moon, and a short note you write to yourself. Then it gets out of your way.

`Waxing gibbous, 82% lit
Full moon in 3 days (Monday 22 December)
Drink some water. Call your friend.`

Why it exists. Some people check the weather when they wake up. I check the moon. I wrote the first version of Tidecount in an afternoon, a long time ago, and I have ported it to every computer I’ve owned since. It is the first thing I see every day, and it has never once crashed.

#### What it does

• Names the current moon phase and how much of the moon is lit.
• Counts the days to the next full moon, in your local time zone, accurate to the calendar day for any date from 1900 to 2100.
• Prints the first line of a text file you write yourself, exactly as you wrote it, in any language or script your terminal can display.

#### What it doesn’t do

No colours. No emoji. No network. No settings, apart from your note. No telemetry, no updates, no opinions about your day. If something goes wrong, it prints what it can and stays quiet. It will never greet you with an error.
Built to last. One file of plain C, using only the standard library. It builds on Linux, Windows and macOS, runs in a few milliseconds, and passes Valgrind and the sanitizers. It should still compile in thirty years. That’s the point.
Your note. Put one line of text in ~/.config/tidecount/reminder on Linux and macOS, or %APPDATA%\tidecount\reminder on Windows. Mine is in a language you won’t find in any dictionary. Yours can say whatever you need to hear in the morning.

**License** Public domain. Take it, change it, put it on your own computers. Let it say good morning to you too.
