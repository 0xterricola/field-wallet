"""Read-only v0.4.1 deployment check against lez-programs c4a66918."""
import argparse
import hashlib
import json
import subprocess

ZONE = '52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb'
TOKEN = 'FWX7CEBW3fkYDYgrJUVvuhDgEP1XEk7QmnVkAjAbaK2Y'
IMAGE = 'f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170'
REGISTRY = '6yM4pBfzJfKFXGzrnUF4GPurGfCnVDYRJfdnCqDLGiCP'
LOADER = 'JAQ5MVHbCkSYRzXunsrNuM2m1LS859PGveHfoYPAmcvZ'
SEGMENTS = [('JCeHghkjzg1r6kPVysQQPJiDedGUufyiD9WySsHhMWCi', 98304),
            ('GaApAW1NFtHgVBWHskUhEny78shGhsmzbDy7msJtd1sk', 98304),
            ('BijgzJKTq6hEaoEpzXVqr2DkKCfvpjZEa9iNeXwHFUef', 28868)]
TOKENS = [('Token A', 'HmECYnR1VwgxM61FcoFPvx2JCF9MDx9jmYKapVx1VGb',
           'DjhVGQa9ERVDKxHt7d1HciF9yRgtFnzbAPAzHWCcSWEh'),
          ('Token B', '88Zf33VCtg8PGFwgEbdWWtLUcPeb5K5tSz7voB5HmRs9',
           'Bsu44dasxpJVgKKFzXTdbqmncYSWPSG8nSRgkBdLkuea')]


def decode(address):
    value = 0
    for char in address:
        value = value * 58 + '123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz'.index(char)
    return value.to_bytes(32, 'big')


def rpc(method, *params):
    body = json.dumps(dict(jsonrpc='2.0', id=1, method=method, params=params))
    reply = subprocess.check_output(['curl', '-q', '-fsS', '--max-time', '25',
                                     '--max-filesize', '2097152', '-H', 'Content-Type: application/json',
                                     '-d', body, 'https://testnet.lez.logos.co'])
    return json.loads(reply)['result']


def states(address):
    return rpc('getAccount', address)['data']['actor_states']


def check(ok, label):
    if not ok:
        raise ValueError(label)


def verify():
    check(rpc('getZoneId') == ZONE and rpc('getChannelId') == '04'*32, 'zone')
    print('Starting block', rpc('getLastBlockId'))
    registry = bytes(states(REGISTRY)[LOADER])
    check(len(registry) == 66 and registry[:33].hex() ==
          '00b234bacfc4b8bd52b83334ab682e50f84d0be20f619e9560ffb19bf44474850f', 'registry')
    program = states(TOKEN)
    header = bytes(program[LOADER])
    check(header[:-1] == b'\0' + bytes.fromhex(IMAGE) + decode(SEGMENTS[0][0]) and
          header[-1] in (0, 1), 'header')
    print('Immutable header' if header[-1] else 'Mutable header', header.hex(), 'registry actor present', REGISTRY in program)
    elf = bytearray()
    for i, (address, size) in enumerate(SEGMENTS):
        raw = bytes(states(address)[LOADER])
        tail = b'\1' + decode(SEGMENTS[i+1][0]) if i+1 < len(SEGMENTS) else b'\0'
        check(raw[:5] == b'\1' + size.to_bytes(4, 'little') and raw[5+size:] == tail, address)
        elf.extend(raw[5:5+size])
    print('ELF bytes', len(elf), 'SHA256', hashlib.sha256(elf).hexdigest())
    check(hashlib.sha256(elf).hexdigest() ==
          '543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313', 'ELF digest')
    definitions = []
    for name, definition, holder in TOKENS:
        raw = bytes(states(definition)[TOKEN])
        prefix = b'\0' + len(name).to_bytes(4, 'little') + name.encode()
        check(raw.startswith(prefix) and raw[len(prefix)+16:] ==
              b'\1' + decode('Bm6y9B5wB1XR7wvEDWNTrqJDqyJexBQ2pmWsrekHzFPZ'), name)
        holding = bytes(states(holder)[TOKEN])
        check(len(holding) == 49 and holding[:33] == b'\1' + decode(definition), holder)
        definitions.append(raw)
        print(name, definition, decode(definition).hex(), 'raw balance', int.from_bytes(holding[33:], 'little'))
    check(states(TOKEN) == program and bytes(states(REGISTRY)[LOADER]) == registry
          and rpc('getZoneId') == ZONE, 'deployment changed')
    print('Ending block', rpc('getLastBlockId'))
    return elf, definitions


def simulate(binary, elf, definitions):
    """Unsigned local execution with synthetic public accounts, balances and fee state."""
    sender = '11'*32
    recipient = '22'*32
    fmt = 'field-official-pair-quote/1'

    def quote(v, expected):
        run = subprocess.run([binary], input=json.dumps(v), text=True, capture_output=True,
                             timeout=60, check=False)
        reply = json.loads(run.stdout)
        check(reply['ok'] is expected and run.returncode == (0 if expected else 1), reply)
        if expected:
            check(reply['format'] == fmt and int(reply['cycles']) > 0, reply)
            print(reply)

    for i, raw in enumerate(definitions):
        definition = decode(TOKENS[i][1]).hex()
        other = decode(TOKENS[1-i][1]).hex()
        params = dict(format=fmt, signer=sender, program=decode(TOKEN).hex(), actor_state='',
                      image=IMAGE, user_elf=elf.hex(), instruction='01'+definition,
                      counterparty=dict(account=definition, actor_state=raw.hex()),
                      balance='100000000', base_fee_exec='8', base_fee_stor='8', height='20',
                      max_gas_exec='10000000', next_base_fee_exec_ceiling='9',
                      next_base_fee_stor_ceiling='9', nonce='1')
        quote(params, True)
        quote(dict(params, format='field-official-root-quote/1'), False)
        quote(dict(params, image='00'*32), False)
        quote(dict(params, counterparty=dict(params['counterparty'], authorizes=True)), False)
        quote(dict(params, counterparty=dict(params['counterparty'], account=sender)), False)

        def holding(asset, amount):
            return '01'+asset+amount.to_bytes(16, 'little').hex()

        params.update(actor_state=holding(definition, 20),
                      instruction='02'+recipient+(7).to_bytes(16, 'little').hex(),
                      counterparty=dict(account=recipient, actor_state=holding(definition, 1)))
        quote(params, True)
        quote(dict(params, actor_state=holding(definition, 6)), False)
        quote(dict(params, counterparty=dict(account=recipient, actor_state=holding(other, 1))), False)
        quote(dict(params, balance='1'), False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--quote-engine', help='Path to the locally built Field unsigned quote helper')
    args = parser.parse_args()
    program, actors = verify()
    if args.quote_engine:
        simulate(args.quote_engine, program, actors)
