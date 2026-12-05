"""Exercise the actual packaged native binding and optional app-owned capture."""
import json
import sys
from contextlib import ExitStack
from pathlib import Path
from tempfile import TemporaryDirectory

tool_dir = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(tool_dir))
from tool import create_runtime
from cytools_core.errors import CyToolError
from cytools_core.transports._native import NativeHost, TraceSession, library, http_call

info = json.loads(library().cytools_native_info())
assert info['cymcp'] == '0.8.0' and info['visionProviders'], info
with TemporaryDirectory(prefix='CyImageLab native ') as temporary:
    root = Path(temporary)
    trace = root / 'host.cytrace'
    with ExitStack() as stack:
        if info['insight']:
            stack.enter_context(TraceSession(trace))
            try:
                with TraceSession(root / 'second.cytrace'):
                    raise AssertionError('A second session was accepted')
            except CyToolError as error:
                assert error.code == 'TraceUnavailable', error
        private_link = 'app://cyimagelab/PRIVATE_LINK_080'
        host = stack.enter_context(NativeHost(lambda _: create_runtime(root / 'runtime'),
            gateway={'codeMode': info['codeMode'], 'documentation': [
                {'id': 'private-link', 'title': 'Test documentation', 'uri': private_link, 'format': 'markdown'}]}))
        def invoke(name, arguments):
            return host.call('sdk', request={'catalogue': 'gateway', 'method': 'invoke',
                                            'name': name, 'arguments': arguments})
        categories = invoke('cy_tools_search', {'view': 'categories'})
        assert categories['total_functions'] == 25, categories
        links = invoke('cy_tools_search', {'view': 'documentation'})['documentation']
        assert links[0]['uri'] == private_link and not links[0]['readable'], links
        assert not invoke('cy_tools_search', {'query': 'PRIVATE_ARGUMENT_080'})['tools']
        if info['codeMode']:
            value = invoke('cy_tools_execute', {'code':
                "const privateScriptMarker = 'PRIVATE_SCRIPT_080'; "
                "const a = await tools.call('tool.list_operations', {}); "
                "const b = await tools.call('runtime.status', {}); return {state: 'PRIVATE_RESULT_080'};"})
            assert value['calls'] == 2 and value['result']['state'] == 'PRIVATE_RESULT_080', value
        secure = stack.enter_context(NativeHost(lambda _: create_runtime(root / 'protected')))
        port = secure.call('start_http', port=0, accessProfile='protected_access')
        url = f'http://127.0.0.1:{port}/v1'
        first = secure.runtime.create_client('First test client')['token']
        second = secure.runtime.create_client('Second test client')['token']
        def remote(token, name, arguments):
            return http_call(url, token, {'catalogue': 'gateway', 'method': 'invoke',
                                         'name': name, 'arguments': arguments})
        for token, name, args in (
                ('', 'cy_tools_search', {}),
                (first, 'cy_tools_call', {'name': 'runtime.release_resources', 'arguments': {}})):
            try:
                remote(token, name, args)
                raise AssertionError('An unauthorized request was accepted')
            except CyToolError as error:
                assert (error.code in ('AuthenticationRequired', 'AccessDenied') or
                        (error.code == 'TransportError' and str(error) == 'HTTP 403')), error
        retained = remote(first, 'cy_tools_call', {'name': 'tool.describe', 'arguments': {},
                                                 'grep': {'text': 'CyImageLab', 'limit': 1}})
        uri = retained['resource']['uri']
        remote(first, 'cy_resources_read', {'uri': uri})
        try:
            remote(second, 'cy_resources_read', {'uri': uri})
            raise AssertionError('A private result was shared with another client')
        except CyToolError as error:
            assert (error.code in ('AccessDenied', 'UnknownResource') or
                    (error.code == 'TransportError' and str(error) in ('HTTP 400', 'HTTP 403', 'HTTP 404'))), error
    if info['insight']:
        content = trace.read_bytes()
        assert len(content) > 256, 'Empty capture'
        assert b'CyMCP.Core/Registry::invoke' in content, 'Missing SDK scopes'
        for value in (b'PRIVATE_SCRIPT_080', b'PRIVATE_RESULT_080', b'privateScriptMarker', b'PRIVATE_ARGUMENT_080',
                      str(root).encode('utf-8'), private_link.encode('utf-8'), first.encode(), second.encode()):
            assert value not in content, value
print('Native binding, capabilities and shared tracing passed:', info)
