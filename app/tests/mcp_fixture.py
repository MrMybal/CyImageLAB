import base64
import hashlib
import json
import os
import subprocess
import sys
import time
from pathlib import Path
from tempfile import TemporaryDirectory


PNG = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jS1sAAAAASUVORK5CYII=')


def verify(executable, directory, fixed):
    image = directory / 'image référence.png'
    image.write_bytes(PNG)
    config = directory / 'réglages.json'
    config.write_text('{"model_profiles": []}', encoding='utf-8')
    command = [executable, '--config', str(config)]
    command += ['--stdio', str(image)] if fixed else ['mcp', '--data-dir', str(directory / 'runtime')]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, encoding='utf-8', env={**os.environ, 'LOCALAPPDATA': str(directory)}) as process:
        sequence = 0

        def exchange(method, params, notification=False):
            nonlocal sequence
            sequence += 1
            message = {'jsonrpc': '2.0', 'method': method, 'params': params}
            if not notification:
                message['id'] = sequence
            process.stdin.write(json.dumps(message) + '\n')
            process.stdin.flush()
            if notification:
                return None
            line = process.stdout.readline()
            if not line:
                raise AssertionError(f'MCP connection closed: {process.stderr.read()}')
            reply = json.loads(line)
            assert reply.get('id') == sequence and 'result' in reply, reply
            return reply['result']

        def call(name, arguments, error=False):
            result = exchange('tools/call', {'name': name, 'arguments': arguments})
            assert result.get('isError', False) == error, result
            if not error:
                return result['structuredContent']['result']

        hello = exchange('initialize', {'protocolVersion': '2025-06-18', 'capabilities': {},
                                        'clientInfo': {'name': 'CyImageLab test', 'version': '1'}})
        assert 'tools' in hello['capabilities'], hello
        exchange('notifications/initialized', {}, notification=True)
        tools = {entry['name'] for entry in exchange('tools/list', {})['tools']}
        assert {'op_analyze_image', 'op_ai_communication_status', 'cy_get_job', 'cy_finish_task', 'cy_export_job'} <= tools
        assert 'op_describe_image' not in tools, tools
        if fixed:
            call('op_analyze_image', {'parameters': {'image': str(image)}}, error=True)
        session = call('cy_begin_task', {})['sessionId']
        args = {'tasks': ['metadata', 'manipulation']}
        if not fixed:
            args['image'] = str(image)
        job = call('op_analyze_image', {'parameters': args, 'sessionId': session})
        deadline = time.monotonic() + 15
        while job['state'] not in ('Completed', 'Failed', 'Cancelled') and time.monotonic() < deadline:
            time.sleep(.05)
            job = call('cy_get_job', {'jobId': job['jobId']})
        assert job['state'] == 'Completed', job
        report = job['outputs']
        assert report['name'] == image.name and report['sha256'] == hashlib.sha256(PNG).hexdigest(), report
        assert any(result['status'] == 'completed' for result in report['results']), report
        assert all('values' not in m for result in report['results'] for m in result['maps']), report
        export = call('cy_export_job', {'jobId': job['jobId'], 'destination': str(directory / 'exports')})
        copy = Path(export['outputs']['reportFile'])
        assert json.loads(copy.read_text(encoding='utf-8'))['sha256'] == report['sha256']
        call('cy_finish_task', {'sessionId': session})
        assert not Path(report['reportFile']).exists() and copy.exists() and image.read_bytes() == PNG
        process.stdin.close()
        process.wait(timeout=8)
        assert process.returncode == 0, process.stderr.read()


if __name__ == '__main__':
    for mode in (False, True):
        with TemporaryDirectory(prefix='CyImageLab MCP ') as temporary:
            verify(sys.argv[1], Path(temporary), mode)
