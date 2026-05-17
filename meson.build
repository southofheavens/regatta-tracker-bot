project('rgt-telegram-bot', 'cpp', default_options: ['cpp_std=c++20'])

cpp = meson.get_compiler('cpp')

poco_foundation = cpp.find_library('PocoFoundation', required: true)
poco_json = cpp.find_library('PocoJSON', required: true)
poco_net = cpp.find_library('PocoNet', required: true)
poco_netssl = cpp.find_library('PocoNetSSL', required: true)
poco_crypto = cpp.find_library('PocoCrypto', required: true)
poco_data = cpp.find_library('PocoData', required: true)
poco_data_postgresql = cpp.find_library('PocoDataPostgreSQL', required: true)
pq = cpp.find_library('pq', required: true)
ssl = cpp.find_library('ssl', required: true)
crypto = cpp.find_library('crypto', required: true)

executable(
  'rgt-telegram-bot',
  files('src/main.cpp', 'src/DotEnv.cpp'),
  include_directories: include_directories('src'),
  dependencies: [
    poco_foundation,
    poco_json,
    poco_net,
    poco_netssl,
    poco_crypto,
    poco_data,
    poco_data_postgresql,
    pq,
    ssl,
    crypto,
  ],
  link_args: [
    '-Wl,-rpath,@executable_path/../lib',
    '-Wl,-rpath,/opt/homebrew/lib',
    '-Wl,-rpath,/usr/local/lib',
  ],
)
