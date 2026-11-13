function verify_poles(root)
% Derive frequency and amplitude T60 independently from the rendered coefficients.
coefficients = readtable(fullfile(root, "coefficients.csv"));
results = table( ...
    'Size', [2 * height(coefficients), 6], ...
    'VariableTypes', ["double", "string", "double", "double", "double", "double"], ...
    'VariableNames', ["rate", "method", "pole_hz", "pole_t60", "radius", "target_pole_error"]);

for i = 1:height(coefficients)
    c = coefficients(i, :);
    theta = 2*pi*c.target_hz/c.rate;
    target = 10^(-3/(c.rate*c.target_t60)) * exp(1i*theta);
    for method = ["rbj", "explicit"]
        actual = roots([1, c.(method + "_a1"), c.(method + "_a2")]);
        pole = actual(imag(actual) > 0);
        assert(isscalar(pole) && abs(pole) < 1, "Expected a stable complex-conjugate pair");
        frequency = angle(pole)*c.rate/(2*pi);
        t60 = -3/(c.rate*log10(abs(pole)));
        if method == "explicit"
            assert(abs(pole-target) < 1e-12, "Explicit pole differs from the target");
        end
        results(2*i - (method == "rbj"), :) = ...
            {c.rate, method, frequency, t60, abs(pole), abs(pole-target)};
    end
end
writetable(results, fullfile(root, "matlab-poles.csv"));
fid = fopen(fullfile(root, "matlab-version.txt"), "w");
assert(fid ~= -1);
cleanup = onCleanup(@() fclose(fid));
fprintf(fid, '%s\n', version);
disp(results);
end
