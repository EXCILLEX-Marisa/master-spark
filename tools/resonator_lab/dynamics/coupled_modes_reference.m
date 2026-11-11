function coupled_modes_reference(manifestPath, outputPath)
% Independent continuous integration and matrix-exponential step reference.
manifest = jsondecode(fileread(manifestPath));
assert(manifest.schema == 1 && strcmp(manifest.model, 'coupled_modes'));
assert(~isfolder(outputPath), 'Output directory must be new');
mkdir(outputPath);
for k = 1:numel(manifest.cases)
    c = manifest.cases(k);
    n = round(c.duration_s * c.sample_rate);
    t = (0:n)' / c.sample_rate;
    assert(abs(t(end) - c.duration_s) < 1e-10);
    omega = 2*pi*(c.frequencies_hz(:) - manifest.carrier_hz);
    damping = log(1000)./c.t60_s(:);
    g = @(time) coupling(c.coupling, time);
    A = @(time) -diag(damping) - 1i * [omega(1), g(time); g(time), omega(2)];
    options = odeset('RelTol', 1e-11, 'AbsTol', 1e-13, 'MaxStep', .0025);
    [~, solution] = ode113(@(time,z) A(time)*z, t, complex(c.initial_amplitude(:)), options);
    writeTrace(fullfile(outputPath, [c.id '.ode.f64']), solution);

    half = diag(exp(-damping/(2*c.sample_rate)));
    z = complex(c.initial_amplitude(:));
    discrete = complex(zeros(n+1, 2));
    discrete(1,:) = z.';
    cachedG = NaN;
    for s = 1:n
        mid = g((s - .5)/c.sample_rate);
        if cachedG ~= mid
            H = [omega(1), mid; mid, omega(2)];
            step = half * expm(-1i*H/c.sample_rate) * half;
            cachedG = mid;
        end
        z = step * z;
        discrete(s+1,:) = z.';
    end
    writeTrace(fullfile(outputPath, [c.id '.split.f64']), discrete);
end
writelines(string(version), fullfile(outputPath, 'version.txt'));
end

function value = coupling(c, t)
if c.duration_s == 0
    value = 2*pi*c.end_hz;
else
    q = max(0, min(1, (t-c.start_s)/c.duration_s));
    value = 2*pi*(c.start_hz + (c.end_hz-c.start_hz)*q^2*(3-2*q));
end
end

function writeTrace(path, state)
stream = fopen(path, 'w', 'ieee-le');
assert(stream >= 0, 'Cannot write state trace');
cleanup = onCleanup(@() fclose(stream));
components = [real(state(:,1)), imag(state(:,1)), real(state(:,2)), imag(state(:,2))];
assert(fwrite(stream, components.', 'double') == numel(components));
end
