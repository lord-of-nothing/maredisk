# maredisk


> "A mare (Old English: mære) is a malicious entity in Germanic and Slavic folklore that sits, walks, or "rides" on people's chests while they sleep, bringing on nightmares."


Пародия на RAM disk, aka simple block device.


Что может:
- создать виртуальный диск в оперативной памяти
- быть отформатирован, как нормальный диск
- быть разбит на разделы, как нормальный диск
- обрабатывать операции чтения и записи
- размер блока задаётся параметром модуля `disk_size_mb` (в МБ)


Чего не может:
- раздваиваться (нельзя создать несколько независимых дисков)
- работать быстро


Потокобезопасность под вопросом.


Для сборки приложен Makefile.
Разрабатывалось и тестировалось на версии ядра 7.0.10 в qemu.


Вдохновлено [древним трактатом](https://lwn.net/Kernel/LDD3/).
