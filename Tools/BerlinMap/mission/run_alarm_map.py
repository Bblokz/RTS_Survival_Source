"""Send berlin_alarm_map.py with one or more steps to my editor's command loop (berlin_editor_server.py, which runs
plain python; UECP's execute_python blocks file access): python run_alarm_map.py <step> [<step> ...]."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CMD = os.path.join(HERE, '..', 'berlin_cmd.py')
TMP = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAlarm/run_step.py'


def main():
    source = open(os.path.join(HERE, 'berlin_alarm_map.py'), encoding='utf-8').read()
    os.makedirs(os.path.dirname(TMP), exist_ok=True)
    for step in sys.argv[1:]:
        with open(TMP, 'w', encoding='utf-8') as handle:
            handle.write(source + f'\nrun_step({step!r})\n')
        print(f'== {step}')
        subprocess.run([sys.executable, CMD, TMP, '--timeout', '900'], check=False)


if __name__ == '__main__':
    main()
