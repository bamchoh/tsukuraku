"""Writes the test projects in projects/plc_check/<driver>/: one screen per driver that someone with a
real PLC can run to check a driver (docs/plc-testing.md).

    python -I tools/gen_plc_check.py

Each project reads a few values of every data type from addresses that exist on most PLCs of that
kind, and writes only to a test area that the tester sets up (write_ranges allow nothing else).
The System > Addresses page reads and writes any other address without changing the project.
"""
import json, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (tag, type, address, dtype, access, what it is)
KITS = {
    's7': {
        'title': 'Siemens S7 check',
        'driver': { 'type': 's7', 'host': '', 'rack': 0, 'slot': 1, 'poll_ms': 500,
                    'write_ranges': ['DB100'] },
        'note': 'S7-1200 / 1500: permit PUT/GET; DB100 with "Optimized block access" off. S7-300: slot 2.',
        'rows': [
            ('mb0',   'int',    'MB0',            'uint8',  'ro', 'marker byte'),
            ('mw2',   'int',    'MW2',            'int16',  'ro', 'marker word'),
            ('md4',   'int',    'MD4',            'int32',  'ro', 'marker double word'),
            ('m00',   'bool',   'M0.0',           'bool',   'ro', 'marker bit'),
            ('ib0',   'int',    'IB0',            'uint8',  'ro', 'inputs'),
            ('qb0',   'int',    'QB0',            'uint8',  'ro', 'outputs'),
            ('t_int', 'int',    'DB100.DBW0',     'int16',  'rw', 'test INT'),
            ('t_dint','int',    'DB100.DBD2',     'int32',  'rw', 'test DINT'),
            ('t_real','float',  'DB100.DBD6',     'float',  'rw', 'test REAL'),
            ('t_bit', 'bool',   'DB100.DBX10.0',  'bool',   'rw', 'test BOOL'),
            ('t_str', 'string', 'DB100.DBB12',    'string', 'rw', 'test STRING[20]'),
        ],
        'lengths': { 't_str': 20 },
    },
    'enip': {
        'title': 'EtherNet/IP check',
        'driver': { 'type': 'enip', 'host': '', 'path': '1,0', 'poll_ms': 500,
                    'write_ranges': ['HMI_Test*'] },
        'note': 'Make the tags HMI_Test_* in the controller (External Access Read/Write). CompactLogix 5380, Micro800, NJ / NX: "path": "none".',
        'rows': [
            ('t_bool', 'bool',   'HMI_Test_Bool',    '', 'rw', 'BOOL'),
            ('t_sint', 'int',    'HMI_Test_Sint',    '', 'rw', 'SINT'),
            ('t_int',  'int',    'HMI_Test_Int',     '', 'rw', 'INT'),
            ('t_dint', 'int',    'HMI_Test_Dint',    '', 'rw', 'DINT'),
            ('t_real', 'float',  'HMI_Test_Real',    '', 'rw', 'REAL'),
            ('t_bit',  'bool',   'HMI_Test_Dint.3',  '', 'rw', 'bit 3 of the DINT'),
            ('t_arr',  'int',    'HMI_Test_Arr[2]',  '', 'rw', 'DINT[10], element 2'),
            ('t_str',  'string', 'HMI_Test_String',  '', 'rw', 'STRING'),
        ],
        'lengths': {},
    },
    'slmp': {
        'title': 'MELSEC SLMP check',
        'driver': { 'type': 'slmp', 'host': '', 'port': 5007, 'frame': '3e', 'poll_ms': 500,
                    'write_ranges': ['D9000-D9019', 'M9000-M9015'] },
        'note': 'Open an SLMP (binary, TCP) port in the CPU or the Ethernet module, allow writing in RUN. Test area: D9000-D9019, M9000-M9015.',
        'rows': [
            ('sd210',  'int',    'SD210',  'uint16', 'ro', 'clock: year'),
            ('sm400',  'bool',   'SM400',  '',       'ro', 'always ON'),
            ('x0',     'bool',   'X0',     '',       'ro', 'input X0'),
            ('y0',     'bool',   'Y0',     '',       'ro', 'output Y0'),
            ('t_int',  'int',    'D9000',  'int16',  'rw', 'test word'),
            ('t_dint', 'int',    'D9002',  'int32',  'rw', 'test double word'),
            ('t_real', 'float',  'D9004',  'float',  'rw', 'test float'),
            ('t_bit',  'bool',   'M9000',  '',       'rw', 'test bit'),
            ('t_wbit', 'bool',   'D9006.3','',       'rw', 'bit 3 of D9006'),
            ('t_str',  'string', 'D9010',  'string', 'rw', 'test string (10 words)'),
        ],
        'lengths': { 't_str': 20 },
    },
    'fins': {
        'title': 'OMRON FINS check',
        'driver': { 'type': 'fins', 'host': '', 'port': 9600, 'poll_ms': 500,
                    'write_ranges': ['D9000-D9019', 'W500-W501'] },
        'note': 'FINS/TCP on port 9600. Test area: D9000-D9019, W500-W501.',
        'rows': [
            ('a351',   'int',    'A351',     'bcd16',  'ro', 'clock: minute, second (BCD)'),
            ('cio0',   'int',    'CIO0',     'uint16', 'ro', 'CIO 0'),
            ('cio100', 'int',    'CIO100',   'uint16', 'ro', 'CIO 100'),
            ('t_int',  'int',    'D9000',    'int16',  'rw', 'test word'),
            ('t_dint', 'int',    'D9002',    'int32',  'rw', 'test double word'),
            ('t_real', 'float',  'D9004',    'float',  'rw', 'test float'),
            ('t_bit',  'bool',   'W500.00',  '',       'rw', 'test bit'),
            ('t_str',  'string', 'D9010',    'string', 'rw', 'test string (10 words)'),
        ],
        'lengths': { 't_str': 20 },
    },
}


def project(name, kit):
    tags = [{ 'name': 'online', 'type': 'bool' }]
    rows = []
    for tag, typ, addr, dtype, access, what in kit['rows']:
        tags.append({ 'name': tag, 'type': typ, **({ 'init': '' } if typ == 'string' else {}) })
        r = { 'tag': tag, 'addr': addr }
        if dtype:
            r['dtype'] = dtype
        if tag in kit['lengths']:
            r['length'] = kit['lengths'][tag]
        if access != 'rw':
            r['access'] = access
        rows.append(r)
    driver = dict(kit['driver'])
    driver['name'] = 'plc'
    driver['status_tag'] = 'online'
    driver['map'] = rows
    return {
        '_note': 'Set the PLC address on the screen ("Set the PLC address"), or "host" here. Read docs/plc-testing.md first: use a PLC that is not running a machine.',
        'title': kit['title'],
        'display': { 'width': 800, 'height': 480 },
        'theme': { 'dark': True },
        'start_screen': 'main',
        'tags': tags,
        'drivers': [driver],
        'screens': ['screens/main.json'],
    }


def screen(kit):
    ch = [
        { 'type': 'label', 'x': 16, 'y': 12, 'text': kit['title'], 'style': { 'font': 24 } },
        # the address of the PLC is set on the device: the driver's page of the system settings
        # (saved in project.local.json, the driver connects again at once) - no text editor needed
        { 'type': 'button', 'x': 330, 'y': 8, 'w': 220, 'h': 36, 'text': 'Set the PLC address',
          'on_click': { 'action': 'goto', 'screen': '__system_driver_plc' } },
        { 'type': 'led', 'x': 570, 'y': 16, 'w': 22, 'h': 22, 'color': '#4caf50', 'bind': 'online' },
        { 'type': 'label', 'x': 600, 'y': 14, 'w': 190, 'long_mode': 'dots', 'text': 'not connected',
          'bind': { 'text': { 'tag': 'online', 'map': { 'true': 'connected', 'false': 'not connected' } } } },
        { 'type': 'label', 'x': 16, 'y': 48, 'w': 768, 'long_mode': 'wrap', 'text': kit['note'], 'style': { 'text_color': '#90a4ae' } },
        { 'type': 'label', 'x': 16, 'y': 92, 'text': 'Tag / address', 'style': { 'text_color': '#90a4ae' } },
        { 'type': 'label', 'x': 400, 'y': 92, 'text': 'Value (rw: tap to write)', 'style': { 'text_color': '#90a4ae' } },
    ]
    y = 118
    step = min(32, (440 - y) // max(1, len(kit['rows'])))
    for tag, typ, addr, dtype, access, what in kit['rows']:
        ch.append({ 'type': 'label', 'x': 16, 'y': y + 4, 'w': 370, 'long_mode': 'dots', 'text': addr + '  (' + what + ')' })
        rw = access == 'rw'
        if typ == 'bool':
            ch.append({ 'type': 'switch' if rw else 'led', 'x': 400, 'y': y, 'w': 56 if rw else 22, 'h': 28 if rw else 22,
                        'bind': tag, **({} if rw else { 'color': '#4caf50' }) })
        elif typ == 'string':
            ch.append({ 'type': 'text_display', 'x': 400, 'y': y, 'w': 300, 'h': 30, 'bind': tag, 'input': rw })
        else:
            ch.append({ 'type': 'numeric_display', 'x': 400, 'y': y, 'w': 200, 'h': 30, 'bind': tag, 'input': rw,
                        'decimals': 3 if typ == 'float' else 0 })
        y += step
    ch.append({ 'type': 'label', 'x': 16, 'y': 448, 'w': 768, 'long_mode': 'dots',
                'text': 'Any other address: hold the top left corner, then System > Addresses.',
                'style': { 'text_color': '#90a4ae' } })
    ch.append({ 'type': 'keyboard', 'align': 'bottom_mid', 'w': '100%', 'h': '45%' })
    return { 'name': 'main', 'children': ch }


def main():
    for name, kit in KITS.items():
        d = os.path.join(ROOT, 'projects', 'plc_check', name)
        os.makedirs(os.path.join(d, 'screens'), exist_ok=True)
        with open(os.path.join(d, 'project.json'), 'w', encoding='utf-8', newline='\n') as f:
            json.dump(project(name, kit), f, indent=2, ensure_ascii=False); f.write('\n')
        with open(os.path.join(d, 'screens', 'main.json'), 'w', encoding='utf-8', newline='\n') as f:
            json.dump(screen(kit), f, indent=2, ensure_ascii=False); f.write('\n')
        print('wrote', os.path.relpath(d, ROOT))


if __name__ == '__main__':
    main()
