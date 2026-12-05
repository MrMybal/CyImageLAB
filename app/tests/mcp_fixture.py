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


def verify(executable, directory, fixed, *, direct=False, code_mode=False, defaults=False, native_profile=False):
    image = directory / 'image référence.png'
    image.write_bytes(PNG)
    config = directory / 'réglages.json'
    config.write_text('{"model_profiles": []}', encoding='utf-8')
    command = [executable, '--config', str(config)]
    settings = {'mode': 'direct' if direct else 'deferred', 'codeMode': code_mode,
                'documentation': [
                    {'id': 'guide', 'title': 'Test guide', 'uri': 'app://cyimagelab/test/guide',
                     'kind': 'ai', 'format': 'markdown'},
                    {'id': 'manual', 'title': 'CyDoc', 'uri': 'https://example.invalid/manual.html#/en/overview',
                     'kind': 'app', 'format': 'cydoc'}],
                'documentationResources': {'app://cyimagelab/test/guide': 'guide.md'}}
    guide = directory / 'guide.md'
    guide.write_text('Agent guide\nPrivate documentation body marker\n', encoding='utf-8')
    gateway_file = directory / 'mcp.json'
    gateway_file.write_text(json.dumps(settings), encoding='utf-8')
    if not defaults:
        command += ['--mcp-config', str(gateway_file)]
    command += ['--stdio', str(image)] if fixed else (
        ['mcp'] if native_profile else ['mcp', '--data-dir', str(directory / 'runtime')])
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, encoding='utf-8', env={**os.environ, 'LOCALAPPDATA': str(directory),
                              'XDG_DATA_HOME': str(directory / 'xdg-data'),
                              'XDG_CONFIG_HOME': str(directory / 'xdg-config')}) as process:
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

        def raw_call(name, arguments, error=False):
            result = exchange('tools/call', {'name': name, 'arguments': arguments})
            assert result.get('isError', False) == error, result
            if not error:
                return result['structuredContent']

        aliases = {'op_analyze_image': 'image.analyze_image', 'cy_begin_task': 'tasks.begin_task',
                   'cy_get_job': 'jobs.get_job', 'cy_finish_task': 'tasks.finish_task',
                   'cy_export_job': 'artifacts.export_job'}

        def call(name, arguments, error=False):
            if direct:
                value = raw_call(name, arguments, error)
            else:
                value = raw_call('cy_tools_call', {'name': aliases[name], 'arguments': arguments}, error)
            if not error:
                return value['result']

        hello = exchange('initialize', {'protocolVersion': '2025-06-18', 'capabilities': {},
                                        'clientInfo': {'name': 'CyImageLab test', 'version': '1'}})
        assert 'tools' in hello['capabilities'], hello
        exchange('notifications/initialized', {}, notification=True)
        tools = {entry['name'] for entry in exchange('tools/list', {})['tools']}
        if direct:
            assert {'op_analyze_image', 'op_ai_communication_status', 'cy_get_job', 'cy_finish_task', 'cy_export_job'} <= tools
            assert 'op_describe_image' not in tools, tools
        else:
            expected = {'cy_tools_search', 'cy_tools_describe', 'cy_tools_call', 'cy_resources_read', 'cy_resources_grep'}
            if code_mode:
                expected.add('cy_tools_execute')
            assert tools == expected, tools
            categories = raw_call('cy_tools_search', {'view': 'categories'})
            assert categories['total_functions'] == 25, categories
            assert {'image', 'communication', 'tool', 'runtime', 'models', 'jobs', 'tasks', 'artifacts'} == {
                row['name'] for row in categories['categories']}, categories
            selected = raw_call('cy_tools_search', {'category': 'image', 'query': 'metadata'})['tools']
            assert len(selected) == 1 and selected[0]['name'] == 'image.analyze_image', selected
            assert 'inputSchema' not in selected[0], selected
            spec = raw_call('cy_tools_describe', {'name': 'image.analyze_image'})['inputSchema']
            assert ('image' in spec['properties']['parameters']['properties']) == (not fixed), spec
            links = raw_call('cy_tools_search', {'view': 'documentation'})['documentation']
            if defaults:
                assert len(links) == 4 and sum(link['readable'] for link in links) == 2, links
                assert sum(link['format'] == 'cydoc' for link in links) == 2, links
                page = raw_call('cy_resources_read', {'uri': links[0]['uri']})
                assert 'CyImageLab agent guide' in json.dumps(page), page
            else:
                # Discovery must not read the body; update it without changing its registered size.
                original = 'Agent guide\nPrivate documentation body marker\n'
                changed = 'Agent guide\nUpdated documentation body marker\n'
                assert len(original.encode()) == len(changed.encode())
                guide.write_text(changed, encoding='utf-8')
                assert links[0]['readable'] and not links[1]['readable'], links
                page = raw_call('cy_resources_read', {'uri': links[0]['uri']})
                assert 'Updated documentation body marker' in json.dumps(page), page
        if fixed:
            call('op_analyze_image', {'parameters': {'image': str(image)}}, error=True)
        session = call('cy_begin_task', {})['sessionId']
        args = {'tasks': ['metadata', 'manipulation']}
        if not fixed:
            args['image'] = str(image)
        job = call('op_analyze_image', {'parameters': args, 'sessionId': session})
        deadline = time.monotonic() + 45
        while job['state'] not in ('Completed', 'Failed', 'Cancelled') and time.monotonic() < deadline:
            time.sleep(.05)
            job = call('cy_get_job', {'jobId': job['jobId']})
        assert job['state'] == 'Completed', job
        report = job['outputs']
        assert report['name'] == image.name and report['sha256'] == hashlib.sha256(PNG).hexdigest(), report
        assert any(result['status'] == 'completed' for result in report['results']), report
        assert all('values' not in m for result in report['results'] for m in result['maps']), report
        if not direct:
            page = raw_call('cy_tools_call', {'name': 'jobs.get_job', 'arguments': {'jobId': job['jobId']},
                'grep': {'text': 'status', 'limit': 1, 'context_lines': 1}})
            matches = len(page['matches'])
            uri = page['resource']['uri']
            while 'nextCursor' in page:
                page = raw_call('cy_resources_grep', {'uri': uri, 'text': 'status', 'limit': 1,
                    'context_lines': 1, 'cursor': page['nextCursor']})
                matches += len(page['matches'])
            assert matches > 1, page
            if code_mode:
                chain = raw_call('cy_tools_execute', {'code':
                    "const job = (await tools.call('jobs.get_job', {jobId: input.jobId})).result; "
                    "const operations = (await tools.call('tool.list_operations', {})).result; "
                    "return {sha256: job.outputs.sha256, hasOperations: operations.length > 0};",
                    'input': {'jobId': job['jobId']}})
                assert chain['calls'] == 2 and chain['result']['sha256'] == report['sha256'], chain
        export = call('cy_export_job', {'jobId': job['jobId'], 'destination': str(directory / 'exports')})
        copy = Path(export['outputs']['reportFile'])
        assert json.loads(copy.read_text(encoding='utf-8'))['sha256'] == report['sha256']
        call('cy_finish_task', {'sessionId': session})
        assert not Path(report['reportFile']).exists() and copy.exists() and image.read_bytes() == PNG
        process.stdin.close()
        process.wait(timeout=30)
        assert process.returncode == 0, process.stderr.read()


if __name__ == '__main__':
    with TemporaryDirectory(prefix='CyImageLab MCP defaults ') as temporary:
        verify(sys.argv[1], Path(temporary), False, code_mode='--without-code-mode' not in sys.argv,
               defaults=True, native_profile='--native-profile' in sys.argv)
    if '--default-only' not in sys.argv:
        for mode, direct, code in ((False, True, False), (False, False, False), (True, False, False),
                                   *(() if '--without-code-mode' in sys.argv else ((False, False, True),))):
            with TemporaryDirectory(prefix='CyImageLab MCP ') as temporary:
                verify(sys.argv[1], Path(temporary), mode, direct=direct, code_mode=code)
