"""Release/fixture separation and CMake refusal checks; no wallet or network."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[3]

def read(p):return (ROOT/p).read_text()

class AdapterReleaseGates(unittest.TestCase):
    def test_ordinary_core_uses_packaged_quote(self):
        text=read('modules/field_wallet/flake.nix')
        self.assertIn('ordinaryLib = withPackagedQuote system pkgs.lib;',text)
        self.assertIn('ordinaryPortable = withPackagedQuote system (pkgs.lib-portable or pkgs.lib);',text)
        self.assertIn('lgx-portable = lgxBundlers.${system}.portable ordinaryPortable;',text)
        self.assertIn('default = combinedWithQuote system pkgs.include ordinaryLib;',text)
        self.assertIn('assert inputs.lez_core.rev == "6f12c2528ac9c113fbc40853dcde10f4eb12dbb2";',text)
        self.assertIn('assert inputs.lez_core.inputs.logos-execution-zone.rev == "347821138182b9daf09b5a8472ef003d959f51b2";',text)
        ordinary=text[text.index('# Ordinary variants only;'):text.index('quote-engine =')]
        self.assertNotIn('devnet',ordinary)
        self.assertNotIn('acceptanceLib',ordinary)
    def test_user_package_does_not_read_fixture_environment(self):
        text=read('modules/field_wallet/src/field_wallet_module.cpp')
        lifecycle=text[text.index('bool disposableRootRequested()\n{'):text.index('#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)',text.index('bool disposableRootRequested()\n{'))]
        self.assertIn('#if defined(FIELD_WALLET_TESTNET_RELEASE_BUILD)\n', lifecycle)
        self.assertIn('return false;', lifecycle)
        self.assertIn('return std::nullopt;', lifecycle)
        env=text[text.index('field::TestnetSubmissionEnvironment testnetSubmissionEnvironment('):text.index('void FieldWalletModule::refreshZoneBinding()')]
        self.assertLess(env.index('if constexpr (field::kTestnetReleaseBuild)'), env.index('env.opt_in = std::getenv'))
        ui=read('modules/field_wallet_ui/src/qml/FieldWalletView.qml')
        self.assertNotIn('Preview transfer',ui)
        self.assertNotIn('activation monitor',ui)
    def test_ordinary_apps_use_normal_dependencies(self):
        for p in ('modules/field_wallet_ui/flake.nix','sdk/cpp/examples/testimonial-demo/flake.nix','sdk/cpp/examples/testimonial-demo/ui/flake.nix'):
            t=read(p)
            args=t[t.index('moduleArgs = {'):t.index('};',t.index('moduleArgs = {'))]
            self.assertIn('flakeInputs = inputs;',args,p)
            self.assertNotIn('fixtureInputs',args,p)
            self.assertNotIn('devnetInputs',args,p)
            self.assertNotIn('acceptanceInputs',args,p)
            self.assertIn('adapter-testnet-acceptance-lgx-portable',t,p)
            self.assertIn('FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE',t,p)
    def test_release_metadata_no_shared_core_dependency(self):
        import json
        self.assertEqual(json.loads(read('modules/field_wallet/metadata.json'))['dependencies'],[])
        self.assertEqual(json.loads(read('modules/field_wallet_ui/metadata.json'))['dependencies'],['field_wallet'])
        self.assertEqual(json.loads(read('sdk/cpp/examples/testimonial-demo/metadata.json'))['dependencies'],['field_wallet'])
        self.assertEqual(json.loads(read('sdk/cpp/examples/testimonial-demo/ui/metadata.json'))['dependencies'],['testimonial'])
    def test_marker_scan_refuses_nonrelease_outputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'lib'
            p.mkdir()
            for marker in ('FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_NOT_FOR_RELEASE','FIELD_WALLET_LOCAL_DEVNET_BUILD_NOT_FOR_RELEASE','FIELD_TESTIMONIAL_LOCAL_FIXTURE_NOT_FOR_RELEASE'):
                (p/'payload').write_text(marker)
                r=subprocess.run(['bash',str(ROOT/'scripts/basecamp/devnet-marker-scan.sh'),tmp],capture_output=True)
                self.assertEqual(r.returncode,1)
            (p/'payload').write_text('ordinary')
            self.assertEqual(subprocess.run(['bash',str(ROOT/'scripts/basecamp/devnet-marker-scan.sh'),tmp],capture_output=True).returncode,0)
    @unittest.skipUnless(shutil.which('cmake'),'cmake not available')
    def test_cmake_mode_and_override_refusals(self):
        # Stub only the external builder function after the actual top-level
        # CMake checks. This is a real configure invocation, not a build.
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp);builder=tmp/'builder';(builder/'cmake').mkdir(parents=True)
            (builder/'cmake/LogosModule.cmake').write_text('function(logos_module)\nendfunction()\n')
            env={**os.environ,'LOGOS_MODULE_BUILDER_ROOT':str(builder)}
            acceptance=['-DFIELD_WALLET_TESTNET_SUBMISSION=ON','-DFIELD_WALLET_TESTNET_RELEASE=OFF','-DFIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE=ON']
            packaged=['-DFIELD_GENERIC_PACKAGED_QUOTE=ON']
            local=['-DFIELD_WALLET_LOCAL_DEVNET=ON','-DFIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES=ON']
            local_registry=['-DFIELD_GENERIC_LOCAL_REGISTRY='+'a'*64,'-DFIELD_GENERIC_LOCAL_ZONE='+'b'*64]
            helper=['-DFIELD_GENERIC_QUOTE_HELPER=/fixture/quote','-DFIELD_GENERIC_R0VM=/fixture/r0vm']
            def run(args):
                return subprocess.run(['cmake','-S',str(ROOT/'modules/field_wallet'),'-B',str(tmp/str(len(list(tmp.iterdir())))),*args],env=env,capture_output=True,text=True)
            for args,needle in [([], 'require the manifest-covered'),(packaged+helper,'Alternate quote helper is permitted only'),(packaged+local_registry,'Alternate registry and zone are permitted only'),(acceptance,'require the manifest-covered'),(acceptance+packaged+helper,'Alternate quote helper is permitted only'),(acceptance+packaged+local_registry,'Alternate registry and zone are permitted only'),(local+helper+packaged,'Alternate quote helper is permitted only'),(local+local_registry[:1],'Alternate registry and zone are permitted only'),(local+local_registry[:1]+['-DFIELD_GENERIC_LOCAL_ZONE=bad'],'canonical lowercase 32-byte hex')]:
                r=run(args);self.assertNotEqual(r.returncode,0,args);self.assertIn(needle,r.stderr,args)
            for args in (packaged,acceptance+packaged,local+helper+local_registry,local+packaged+local_registry):
                r=run(args);self.assertEqual(r.returncode,0,r.stderr)

if __name__=='__main__':unittest.main()
